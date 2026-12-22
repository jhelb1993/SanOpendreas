#include "game/contact_geometry.h"
#include "../../platform/nds/assets/ds_formats.h"
#include "../../engine/clock.h"
#include "game/carrec.h"
#include "game/particles.h"
#include "game/scm_vm.h"
#include "game/scene_search.h"
#include "game/peddata.h"
#include "game/ped_reaction.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <set>
#include <string>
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
	for (int i = 0; i < 5; ++i) { b.pI8(-1); b.pI32(0); }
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

static void testMissionResult() {
	struct ResultHost : scm::Host {
		int passed=0,respect=0;
		int getIntStat(int id) override { return id==147 ? passed : respect; }
		void setIntStat(int id,int value) override {
			assert(id==147 || id==224);
			(id==147 ? passed : respect)=value;
		}
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	Builder b;
	b.op(0x0318); b.pShortStr("INTRO_1");
	b.op(0x01E3); b.pShortStr("M_PASSR"); b.pI8(3); b.pI16(5000); b.pI8(1);
	b.op(0x0998); b.pI8(3);
	b.op(0x00D8); b.op(0x004E);
	assert(vm.openBuffer(b.buf.data(),b.pos(),128) && vm.startThread(0,0,"intro1",true)>=0);
	vm.update(0);
	assert(!vm.campaignBusy() && host.passed==1 && host.respect==3);
	assert(!strcmp(vm.lastMission(),"INTRO_1"));
	const auto& hud=vm.missionHud();
	assert(hud.big.active() && hud.big.numbers[0]==3 && hud.statMs==3000);
	vm.update(3000);
	assert(!hud.statMs && hud.big.active());
	vm.update(2000);
	assert(!hud.big.active() && host.passed==1);
	assert(vm.openBuffer(b.buf.data(),6,128) && vm.startThread(0)>=0);
	vm.update(0);
	assert(vm.thread(0)->faulted && !*vm.lastMission() && host.passed==1);
}

static void testRecordsClockAndHealthCare() {
	struct RecordHost : scm::Host {
		int stats[343]{}, lang=0;
		float bmx=0;
		sa_clock clock{23,59,31,12,7,0};
		void advanceDay() override { sa_clock_next_day(&clock); }
		int language() override { return lang; }
		int getIntStat(int id) override { assert(id>=0 && id<343); return stats[id]; }
		void setIntStat(int id,int value) override { assert(id>=0 && id<343); stats[id]=value; }
		float getFloatStat(int id) override { assert(id==49); return bmx; }
		void setFloatStat(int id,float value) override { assert(id==49); bmx=value; }
	} host;
	Builder b;
	auto record=[&](int op,int id,int value) { b.op(op); b.pI16(id); b.pI16(value); };
	auto metric=[&](int off,bool neg) {
		b.op(0x0424,neg); b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1); b.patchI32(skip,b.pos());
	};
	for (int time:{92,80,95,0,-1}) {
		record(0x042E,301,time);
		record(0x042E,49,time);
	}
	for (int place:{3,1,2,0}) record(0x0582,294,place);
	b.op(0x0595);
	for (int bonus:{8,2}) { b.op(0x0998); b.pI8(bonus); }
	b.op(0x088E);
	b.op(0x0425); b.pF32(3.048f); b.pGlobal(0);
	b.op(0x042D); b.pI16(-10); b.pGlobal(4);
	b.op(0x042D); b.pI32(INT32_MAX); b.pGlobal(8);
	metric(12,true);
	record(0x0414,0,1);
	b.op(1); b.pI8(0);
	metric(16,false);
	record(0x0414,1,1); record(0x0414,1,0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0,0,"RACE")>=0);
	vm.update(16);
	assert(host.stats[301]==80 && host.stats[294]==1 && host.bmx==80);
	assert(host.stats[147]==1 && !strcmp(vm.lastOddJob(),"race") && host.stats[224]==10);
	assert(host.stats[134]==1 && host.clock.day==1 && host.clock.month==1 && host.clock.weekday==1);
	assert(host.clock.hour==23 && host.clock.minute==59);
	assert(sa_clock_next_minute(&host.clock) && host.clock.day==2 && host.clock.weekday==2);
	for (unsigned month=1;month<=12;month++) {
		const unsigned last=month==2 ? 29 : month==4 || month==6 || month==9 || month==11 ? 30 : 31;
		sa_clock natural{23,59,last-1,month,7,0}, script=natural;
		assert(sa_clock_next_minute(&natural));
		assert(natural.day==1 && natural.month==month%12+1 && natural.weekday==1);
		assert(!natural.hour && !natural.minute && natural.minutes_passed==1);
		sa_clock_next_day(&script);
		assert(script.day==last && script.month==month && script.weekday==1);
		sa_clock_next_day(&script);
		assert(script.day==1 && script.month==month%12+1 && script.weekday==2);
	}
	assert(fabsf(vm.globalFloat(0)-10)<.001f && vm.globalInt(4)==-32 && vm.globalInt(8)==INT32_MAX);
	assert(vm.globalInt(12)==1);
	auto& restart=vm.restarts();
	assert(restart.restartFine(true,3)==300 && restart.restartFine(false,0)==0);
	assert(restart.restartFine(false,0)==100);
	host.lang=4;
	vm.update(16);
	assert(vm.globalInt(16)==1 && restart.restartFine(false,0)==100);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Race records, odd jobs, respect, calendar, units and one-shot hospital fees\n");
}

static void testDeathArrest() {
    struct Host : scm::Host {
        bool dead=false, busted=false;
        bool isPlayerDead() override { return dead; }
        bool arrested(int h) override { return h==1 && busted; }
    } host;
    for (int mode=0;mode<3;++mode) {
        host.dead=host.busted=false;
        Builder b;
        b.op(0x0180); b.pGlobal(12);
        b.op(0x0111); b.pI8(mode!=2);
        b.op(0x0050); auto outer=b.pos()+1; b.pI32(0);
        b.op(0x0112); b.op(1); b.pI16(5000);
        b.patchI32(outer,b.pos());
        b.op(0x0050); auto inner=b.pos()+1; b.pI32(0);
        b.op(0x0051);
        b.patchI32(inner,b.pos());
        b.op(1); b.pI16(20000);
        scm::Vm vm;
        vm.setHost(&host);
        assert(vm.openBuffer(b.buf.data(),b.pos(),128,false));
        vm.setGlobalInt(12,1);
        int id=vm.startThread(0,0,"death",true);
        assert(id>=0);
        vm.update(16);
        assert(vm.thread(id)->stackDepth==2);
        host.dead=mode!=1;
        host.busted=mode==1;
        vm.update(16);
        const auto& t=*vm.thread(id);
        assert(!t.faulted && t.doneDeathArrest==(mode!=2));
        assert(mode==2 ? t.stackDepth==2 && vm.globalInt(12)==1 :
               t.condResult && !t.stackDepth && !vm.globalInt(12));
    }
    puts("  [PASS] 0111/0112 mission death, arrest and disabled check");
}

static void testFailCurrentMission() {
	struct FailureHost : scm::Host {
		int cleanups=0;
		void onMissionCleanup() override { ++cleanups; }
	} host;
	Builder b;
	auto call=[&] { b.op(0x0050); auto addr=b.pos()+1; b.pI32(0); return addr; };
	auto mark=[&](int off) { b.op(0x0004); b.pGlobal(off); b.pI8(1); };
	const auto outer=call();
	mark(0); b.op(0x00D8); b.op(0x004E);
	b.patchI32(outer,b.pos());
	const auto inner=call();
	mark(4); b.op(0x0051);
	b.patchI32(inner,b.pos());
	b.op(1); b.pI16(30000); mark(8); b.op(0x0051);
	const auto controller=b.pos();
	b.op(0x045C); mark(12); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int id=vm.startThread(0,0,"race",true);
	assert(id>=0 && vm.startThread(controller)>=0);
	vm.update(16);
	assert(vm.globalInt(12)==1 && !vm.thread(id)->stackDepth);
	vm.update(16);
	assert(!vm.thread(id)->active && host.cleanups==1 && vm.globalInt(0)==1);
	assert(!vm.globalInt(4) && !vm.globalInt(8));
	vm.setGlobalInt(12,0);
	assert(vm.startThread(controller,0,"flat",true)>=0);
	vm.update(16);
	assert(host.cleanups==2 && !vm.globalInt(12));
	assert(vm.startThread(controller)>=0);
	vm.update(16);
	assert(host.cleanups==2 && vm.globalInt(12)==1);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Mission failure unwinds nested calls and handles flat and absent missions\n");
}

static void testScriptMathAndClock() {
	struct MathHost : scm::Host {
		bool moved=false;
		void getTimeOfDay(int& h,int& m) override { h=23; m=55; }
		void setTrainPos(int h,float x,float y,float z) override {
			assert(h==7 && x==2 && y==3 && z==4);
			moved=true;
		}
	} host;
	Builder b;
	auto flag=[&](int off) {
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1); b.patchI32(skip,b.pos());
	};
	b.op(0x07C7); b.pI8(7); b.pF32(2); b.pF32(3); b.pF32(4);
	b.op(0x0004); b.pGlobal(0); b.pI8(-3);
	b.op(0x0006); b.pLocal(0); b.pI8(-3);
	for (int i=0;i<8;++i) {
		auto var=[&] { if (i&1) b.pLocal(0); else b.pGlobal(0); };
		// Strict comparisons fail at equality, inclusive ones succeed there.
		const int greater=(i&2) ? -2 : -4;
		const int less=(i&2) ? -4 : -2;
		const int constants[]={i&4 ? -3 : greater, i&4 ? less : -3};
		for (int j=0;j<2;++j) {
			b.op(0x04B0+i,j==1);
			if (!(i&2)) var();
			b.pI8(constants[j]);
			if (i&2) var();
			flag(4+8*i+4*j);
		}
	}
	b.op(0x0098); b.pGlobal(68);
	b.op(0x00C1); b.pI8(0); b.pI8(5); b.pGlobal(72);
	b.op(0x00C1); b.pI8(23); b.pI8(55); b.pGlobal(76);
	auto floats=[&](int op,std::initializer_list<float> values) {
		b.op(op);
		for (float value:values) b.pF32(value);
	};
	floats(0x05A4,{1,0,0,-2}); b.pGlobal(80);
	floats(0x05A4,{0,0,1,0}); b.pGlobal(84);
	floats(0x0604,{1,0}); b.pGlobal(88);
	floats(0x0656,{-725}); b.pGlobal(92);
	floats(0x0656,{720}); b.pGlobal(96);
	floats(0x05A5,{0,0,4,2,3,0,2,2}); flag(100);
	floats(0x05A5,{0,0,4,2,0,3,2,2}); flag(104);
	floats(0x05B0,{0,0,4,4,0,4,4,0}); b.pGlobal(108); b.pGlobal(112); flag(116);
	floats(0x05B0,{0,0,1,1,0,1,1,2}); b.pGlobal(120); b.pGlobal(124); flag(128);
	floats(0x05B0,{0,0,1,0,2,-1,2,1}); b.pGlobal(132); b.pGlobal(136); flag(140);
	floats(0x05B0,{0,0,1,0,1,0,1,1}); b.pGlobal(144); b.pGlobal(148); flag(152);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(host.moved && vm.globalInt(0)==-3);
	for (int off=4;off<68;off+=4) assert(vm.globalInt(off)==1);
	assert(vm.globalFloat(68)>=0 && vm.globalFloat(68)<1);
	assert(vm.globalInt(72)==10 && !vm.globalInt(76));
	assert(fabsf(vm.globalFloat(80)-90)<.001f && vm.globalFloat(84)==0);
	assert(fabsf(vm.globalFloat(88)-270)<.001f && vm.globalFloat(92)==355 && vm.globalFloat(96)==0);
	assert(vm.globalInt(100) && !vm.globalInt(104));
	assert(vm.globalFloat(108)==2 && vm.globalFloat(112)==2 && vm.globalInt(116));
	for (int off:{120,132})
		assert(vm.globalFloat(off)==-1000000 && vm.globalFloat(off+4)==-1000000 && !vm.globalInt(off+8));
	assert(vm.globalFloat(144)==1 && vm.globalFloat(148)==0 && vm.globalInt(152));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Script math, constant comparisons, midnight and train operands\n");
}

static void testPadSaveAndDebugView() {
	struct MenuHost : scm::Host {
		bool debug=false;
		bool widescreenOption() override { return false; }
		bool usingJoypad() override { return true; }
		int padState(int pad,int button) override { return !pad && !button ? -128 : 0; }
		bool debugCamera(scm::CameraView& view) override {
			if (!debug) return false;
			view.eye[0]=4; view.eye[1]=5; view.eye[2]=6;
			return true;
		}
		scm::CameraView gameCamera() override {
			scm::CameraView view;
			view.target[0]=1; view.target[1]=2; view.target[2]=3;
			return view;
		}
	} host;
	Builder b;
	auto query=[&](int op,int off,bool neg=false) {
		b.op(op,neg); b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	b.op(0x00E2); b.pI8(0); b.pI8(0); b.pGlobal(0);
	b.op(0x02A3); b.pI8(1);
	b.op(0x0960); b.pI8(0); b.pI8(0);
	query(0x0A2B,4,true); query(0x0A4B,8); query(0x05A0,12,true);
	b.op(0x0463); b.pGlobal(16); b.pGlobal(20); b.pGlobal(24);
	query(0x03D9,28); b.op(0x03D8); query(0x03D9,32,true);
	b.op(1); b.pI8(0);
	query(0x03D9,36); query(0x05A0,40);
	b.op(0x0454); b.pGlobal(44); b.pGlobal(48); b.pGlobal(52);
	b.op(0x0A48); b.pI8(1);
	b.op(0x0960); b.pI8(1); b.pI8(1);
	b.op(1); b.pI8(0);
	b.op(0x03D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(vm.globalInt(0)==-128 && vm.globalInt(4) && vm.globalInt(8) && vm.globalInt(12));
	assert(vm.globalFloat(16)==1 && vm.globalFloat(20)==2 && vm.globalFloat(24)==3);
	assert(vm.globalInt(28) && vm.globalInt(32) && vm.saveMenuRequested());
	assert(!vm.rules().vitalStats && !vm.rules().canPause());
	vm.saveMenuShown();
	host.debug=true;
	vm.update(16);
	assert(vm.globalInt(36) && vm.globalInt(40) && !vm.saveMenuRequested());
	assert(vm.globalFloat(44)==4 && vm.globalFloat(48)==5 && vm.globalFloat(52)==6);
	assert(vm.rules().vitalStats && vm.rules().canPause());
	vm.update(16);
	assert(vm.saveMenuRequested() && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(!vm.saveMenuRequested() && !vm.rules().scriptWidescreen);
	printf("  [PASS] Pad, save menu handshake, pause rules and debug camera\n");
}

static void testGangWarAndPedPolicies() {
	struct GangHost : scm::Host {
		peddata::Zone turf{};
		int gangZoneIndex(const char* label) override {
			if (!strcmp(label,"GAN2") || !strcmp(label,"gan2")) return 377;
			if (!strcmp(label,"GAN1")) return 0;
			if (label[0]=='Z' && label[1]>='1' && label[1]<='8') return label[1]-'0';
			return -1;
		}
		bool fighting=false,mission=false;
		float px=1;
		bool ambientEvents() override { return true; }
		bool gangMission() override { return mission; }
		void getPlayerPos(float& x,float& y,float& z) override { x=px; y=z=0; }
		peddata::Zone* gangZones(int& n) override { n=1; return &turf; }
		int searches=0;
		bool doesCharExist(int h) override { return h==1 || (h>=100 && h<=103); }
		bool isCharDead(int h) override { return h==103; }
		void zoneName(float x,float,float,bool info,char out[8]) override {
			assert(info);
			memcpy(out,x>0 ? "GAN1" : "GAN2",4);
		}
		peddata::Zone* scriptZone(const char* label) override {
			return !strcmp(label,"GAN1") || !strcmp(label,"GAN2") ? &turf : nullptr;
		}
		bool gangOpposition(int gang,float x,float y) override {
			assert(gang==0 && x==1 && y==0);
			return fighting;
		}
		int nearestIdlePed(float x,float y,float z,float r) override {
			assert(x==1 && y==2 && z==3 && r==4);
			++searches;
			return 102;
		}
	} host;
	host.turf.gang[0]=20;
	Builder b;
	auto one=[&](int op,int value) { b.op(op); b.pI8(value); };
	auto wait=[&] { one(1,0); };
	auto query=[&](int op,int off,bool neg=false) {
		b.op(op,neg); b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	one(0x0879,1); one(0x08EA,0); one(0x0983,1);
	one(0x0631,0); b.pI8(100); one(0x0631,0); b.pI8(103);
	one(0x046D,1); b.pGlobal(0);
	one(0x046D,100); b.pGlobal(4);
	for (int i=0;i<2;++i) {
		b.op(0x08E5); b.pF32(1); b.pF32(2); b.pF32(3); b.pF32(i ? -1 : 4); b.pGlobal(8+4*i);
	}
	for (char c='1';c<='8';++c) {
		const char key[]={'Z',c,0};
		b.op(0x090C); b.pShortStr(key);
	}
	b.op(0x090C); b.pShortStr("UNKNOWN");
	b.op(0x090C); b.pShortStr("GAN2");
	b.op(0x090C); b.pShortStr("gan2");
	query(0x087A,16,true); wait();
	one(0x08EA,1); one(0x08AC,1);
	b.op(0x08B3); b.pShortStr("gan1"); wait();
	query(0x087A,20); query(0x0A03,24,true); wait();
	one(0x08AC,0); query(0x0A03,28,true); wait();
	query(0x0A03,32); query(0x087A,36); wait();
	b.op(0x090D); one(0x0983,0); query(0x087A,40,true); wait();
	one(0x0879,0); query(0x087A,44,true); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	const auto& war=vm.rules().war;
	auto casualty=[&](int gang=0,float x=1) { return vm.gangCasualty(gang,x,0,0); };
	vm.update(16);
	assert(vm.globalInt(0)==1 && !vm.globalInt(4) && vm.globalInt(8)==102 && !vm.globalInt(12));
	assert(host.searches==1 && !war.random && !war.gangsOnly() && vm.globalInt(16));
	assert(war.count==9 && war.contains(8) && war.contains(377));
	assert(!casualty() && casualty(0,-1));
	vm.update(16);
	assert(war.gangsOnly() && war.training && !casualty(0,-1) && !casualty(1));
	assert(!casualty(2) && casualty() && casualty() && !war.active());
	assert(casualty() && war.active() && !war.visible());
	vm.update(1000);
	assert(vm.globalInt(20) && vm.globalInt(24));
	vm.update(2000);
	assert(vm.globalInt(28) && war.visible());
	host.fighting=true;
	vm.update(500);
	assert(vm.globalInt(32) && vm.globalInt(36));
	host.fighting=false;
	vm.update(5000);
	assert(!war.contains(377) && !war.contains(8));
	assert(vm.globalInt(40) && !war.active() && !war.only && !war.count && !*war.trainingZone);
	assert(casualty(0,-1) && casualty(0,-1) && casualty(0,-1) && war.active());
	vm.update(16);
	assert(vm.globalInt(44) && !war.active() && !casualty());
	assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	host.fighting=true;
	host.mission=true;
	vm.enableGangWars(true);
	assert(!casualty());
	host.mission=false;
	assert(casualty() && casualty());
	vm.update(30000);
	assert(casualty() && !war.active());
	assert(casualty() && casualty());
	for (int wave=1;wave<=3;++wave) {
		vm.waveDefeat();
		vm.update(3000);
		assert(war.local.phase==scm::GangWar::Fighting && war.local.wave==wave && !war.local.defeated);
		for (int i=0;i<wave;++i) vm.waveDefeat();
		vm.update(500);
	}
	assert(!war.active() && host.turf.grove() && host.turf.capturedFrom==1 && !casualty());
	vm.stopAllThreads();
	assert(vm.rules().gangWars);
	vm.update(179999);
	assert(!war.active());
	vm.update(1);
	assert(war.local.defending);
	vm.update(5000);
	assert(war.local.phase==scm::GangWar::Fighting);
	host.px=120;
	vm.update(500);
	assert(!war.active() && !host.turf.grove() && !host.turf.capturedFrom && host.turf.gang[0]);
	puts("PASS gang population policies, zone filters, conquest, defence, followers and idle ped query");
}

static void testPlaneOrdersAndVehicleParts() {
	using Order=scm::PlaneOrder;
	struct FlightHost : scm::Host {
		Order orders[3]{};
		int count=0,paint=-1,alpha=255;
		float throttle=0,offset=0;
		bool started=false,up=false;
		void planeOrder(int h,const Order& order) override {
			assert(h==2 && count<3);
			orders[count++]=order;
		}
		void planeStart(int h) override { assert(h==2); started=true; }
		void planeThrottle(int h,float t) override { assert(h==2); throttle=t; }
		void landingGear(int h,bool state) override { assert(h==2); up=state; }
		float gearPosition(int h) override { return h==2 && up ? 1.f : 0.f; }
		void vehicleAlpha(int h,int a) override { assert(h==3); alpha=a; }
		void moveComponent(int h,float v) override { assert(h==3); offset=v; }
		float componentOffset(int h) override { return h==3 ? offset : 0.f; }
		void paintjob(int h,int n) override { assert(h==3); paint=n; }
		int currentPaint(int h) override { return h==3 ? paint : -1; }
	} host;
	Builder b;
	auto op=[&](int code,int h=2) { b.op(code); b.pI8(h); };
	op(0x0745); op(0x0742); b.pF32(.4f);
	op(0x04D2); b.pF32(0); b.pF32(200); b.pF32(60); b.pF32(10); b.pF32(20);
	op(0x070F); b.pF32(90); b.pF32(35); b.pF32(45);
	op(0x0710); b.pI8(100); b.pI8(-1); b.pF32(12);
	op(0x08E6); b.pI8(1); op(0x091F); b.pGlobal(0);
	op(0x0594,3); b.pI16(128);
	op(0x08A4,3); b.pF32(.75f); op(0x098D,3); b.pGlobal(4);
	op(0x06ED,3); b.pI8(2); op(0x0988,3); b.pGlobal(8);
	op(1,0);
	op(0x0594,3); b.pI16(300);
	op(0x08A4,3); b.pF32(-1); op(0x098D,3); b.pGlobal(12);
	op(0x0742); b.pF32(2); op(0x0742); b.pF32(NAN);
	op(0x08E6); b.pI8(0); op(0x091F); b.pGlobal(16);
	op(0x0988,7); b.pGlobal(20);
	op(0x070F); b.pF32(NAN); b.pF32(0); b.pF32(2);
	op(1,0); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	assert(tid>=0);
	vm.update(16);
	assert(host.started && host.throttle==.4f && host.count==3 && host.alpha==128);
	assert(vm.globalFloat(0)==1 && vm.globalFloat(4)==.75f && vm.globalInt(8)==2);
	const auto& point=host.orders[0];
	const auto& heading=host.orders[1];
	auto follow=host.orders[2];
	assert(point.mode==Order::Point && point.z==60 && point.low==10 && point.high==20);
	assert(heading.mode==Order::Heading && heading.x==90);
	assert(follow.mode==Order::Follow && follow.actor==100 && follow.car==-1 && follow.low==12);
	float pos[]={0,0,40},north[]={0,1,0},v[3]{};
	assert(point.velocity(pos,north,10,.4f,.05f,v));
	assert(v[0]==0 && v[1]==20 && v[2]==-6);
	assert(heading.velocity(pos,north,10,.4f,.05f,v));
	assert(v[0]<0 && v[1]>19 && v[2]==5);
	follow.y=100; follow.z=31;
	assert(follow.velocity(pos,north,10,1,.05f,v) && v[1]==35 && v[2]==3);
	const float moving[]={12,0,0},idle[]={0,0,0};
	auto far=follow;
	// The distant target crosses our nose, so aim ahead of it.
	far.y=180;
	assert(far.followCourse(pos,north,moving,1)==1 && far.x>0);
	auto close=follow;
	close.y=10;
	assert(close.followCourse(pos,north,moving,1)==0 && close.x<0);
	close.x=0;
	assert(close.followCourse(pos,north,idle,.8f)==0 && close.x>0);
	assert(close.velocity(pos,north,10,0,.1f,v) && v[0]>0 && v[1]>0);
	assert(!close.velocity(pos,north,10,0,0,v));
	pos[1]=200; pos[2]=30;
	assert(!point.velocity(pos,north,10,.4f,.05f,v));
	vm.update(16);
	assert(host.count==3 && host.alpha==255 && host.throttle==1);
	assert(vm.globalFloat(12)==0 && vm.globalFloat(16)==0 && vm.globalInt(20)==-1);
	assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("PASS plane orders, altitude limits, throttle, gear, vehicle alpha, parts and paint");
}

static void testProgressZonesAndStunts() {
	struct ProgressHost : scm::Host {
		peddata::Zone zones[4]{};
		float stats[2]{};
		int getMoney() override { return 350; }
		float getFloatStat(int id) override { assert(unsigned(id)<2); return stats[id]; }
		void setFloatStat(int id,float n) override { assert(unsigned(id)<2); stats[id]=n; }
		peddata::Zone* gangZones(int& n) override { n=4; return zones; }
		void zoneName(float x,float y,float z,bool info,char out[8]) override {
			assert(x==1 && y==2 && z==3);
			memcpy(out,info ? "GAN1" : "GAN",info ? 4 : 3);
		}
	} host;
	host.zones[0].gang[1]=20;
	host.zones[1].gang[0]=20;
	host.zones[2].gang[0]=host.zones[2].gang[2]=10;
	host.zones[2].gang[1]=15; // tied opponents, not controlled by Grove
	Builder b;
	auto check=[&](int off) {
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto zone=[&](int op,int off) {
		b.op(op); b.pF32(1); b.pF32(2); b.pF32(3);
		b.u8(scm::PARAM_GLOBAL_SHORT_STR); b.u16(off);
	};
	b.op(0x010A); b.pI8(0); b.pI16(349); check(0);
	b.op(0x010A,true); b.pI8(0); b.pI16(350); check(4);
	b.op(0x030D); b.pI8(40);
	b.op(0x030C); b.pI8(5); b.op(0x058C); b.pGlobal(8);
	b.op(0x030C); b.pI8(40); b.op(0x058C); b.pGlobal(12);
	b.op(0x07A6); b.pF32(2046); b.pF32(-1636); b.pF32(14);
	b.pGlobal(16); b.pGlobal(20); b.pGlobal(24);
	for (int i=0;i<2;++i) {
		b.op(0x0703); b.pF32(2046); b.pF32(-1636); b.pF32(2047); b.pF32(-1635); b.pI8(99+i);
		b.op(0x08E1); b.pGlobal(28+i*4);
	}
	zone(0x0843,36); zone(0x08F1,44);
	b.op(0x08E2); b.pGlobal(52);
	b.op(0x07F1); b.pI8(0); check(56); wait();
	b.op(0x07F2); b.pI8(0); check(60); wait();
	b.op(0x04FC); b.pI8(0);
	for (int i=0;i<6;++i) b.pGlobal(64+4*i);
	b.op(0x07F2,true); b.pI8(0); check(88);
	b.op(0x08E2); b.pGlobal(92); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto& s=vm.stunts;
	s.sample(1,true,0,.5f,0,.2f,100,0,0);
	s.sample(1,true,10,.01f,0,.2f,100,0,0);
	s.sample(1,true,10,.3f,0,0,100,0,0);
	assert(s.active==scm::StuntStats::None);
	s.sample(1,true,10,.3f,0,.2f,60,.6f,0);
	s.sample(1,true,10,.3f,0,.2f,40,1,0);
	vm.update(16);
	assert(vm.globalInt(0) && vm.globalInt(4) && vm.globalFloat(8)==12.5f && vm.globalFloat(12)==100);
	assert(vm.globalFloat(16)==2046.375f && vm.globalFloat(20)==-1635.875f && vm.globalFloat(24)==13.625f);
	assert(vm.globalInt(28)==0 && vm.globalInt(32)==1);
	assert(vm.globalInt(36)==0x4e4147 && vm.globalInt(44)==0x314e4147);
	assert(vm.globalInt(52)==50 && vm.globalInt(56));
	s.sample(1,true,5,-.3f,0,.1f,200,1,1);
	vm.update(16);
	assert(vm.globalInt(60));
	s.sample(2,false,3,0,.4f,.4f,100,0,0);
	s.sample(2,false,15,0,0,.4f,100,0,0);
	host.zones[0].gang[1]=host.zones[1].gang[0]=0;
	vm.update(16);
	assert(vm.globalInt(64)==100 && fabsf(vm.globalFloat(68)-2)<.001f);
	assert(vm.globalInt(72)==100 && fabsf(vm.globalFloat(76)-1)<.001f);
	assert(vm.globalInt(80)==200 && fabsf(vm.globalFloat(84)-1)<.001f);
	assert(vm.globalInt(88) && !vm.globalInt(92));
	s.sample(3,true,10,.5f,0,-.2f,300,0,0);
	assert(s.active==scm::StuntStats::None);
	s.sample(3,true,10,.5f,0,.2f,250,1,1);
	assert(s.shown==scm::StuntStats::Wheelie && fabsf(s.last[1].distance-sqrtf(2.f))<.001f);
	s.sample(3,true,15,0,0,.2f,50,1,2);
	assert(s.active==scm::StuntStats::None && s.shown==scm::StuntStats::Wheelie);
	s.sample(3,true,15,0,0,.2f,1500,1,2);
	assert(s.shown==scm::StuntStats::None);
	s.sample(3,true,5,-.5f,0,.2f,50,500,500);
	assert(s.last[2].distance==0);
	assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(!s.last[1].ms && s.active==scm::StuntStats::None);
	puts("PASS progress, graffiti, zone labels, territory and wheel contact statistics");
}

static void testExtendedMessages() {
	struct TextHost : scm::Host {
		const char* messageText(const char* key) override {
			if (!strcmp(key,"SIX")) return "~1~ ~1~ ~1~ ~1~ ~1~ ~1~";
			if (!strcmp(key,"THREE")) return "~r~~1~~n~~1~ ~1~";
			if (!strcmp(key,"FOUR")) return "~1~ ~1~ ~1~ ~1~";
			if (!strcmp(key,"DEST")) return "Go to ~a~";
			if (!strcmp(key,"NAME")) return "Ganton";
			if (!strcmp(key,"CASH")) return "$~1~";
			return nullptr;
		}
		int formattedWidth(const char* text,const scm::TextStyle&) override {
			assert(!strcmp(text,"$-123"));
			return (int)strlen(text)*5;
		}
	} host;
	Builder b;
	auto label=[&](int op,const char* key) { b.op(op); b.pShortStr(key); };
	auto var=[&](int off,bool wide=false) {
		b.u8(wide ? scm::PARAM_GLOBAL_LONG_STR : scm::PARAM_GLOBAL_SHORT_STR); b.u16(off);
	};
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto duration=[&]{ b.pI8(100); b.pI8(2); };
	auto numbers=[&](int op,const char* key,int count) {
		label(op,key);
		for (int i=0;i<count;++i) b.pI8(i-2);
		duration();
	};
	b.op(0x05A9); var(0); b.pShortStr("abc");
	b.op(0x05A9); var(8); b.pShortStr("defghijk");
	b.op(0x098C); var(0); var(8); var(0);
	b.op(0x098B); var(0); var(8); var(16,true);
	b.op(0x098B); var(16,true); var(16,true); var(16,true);
	label(0x0A08,"CASH"); b.pI8(-123); b.pGlobal(32);
	label(0x0A08,"MISSING"); b.pI8(1); b.pGlobal(36);
	label(0x00BA,"FIRST"); duration();
	label(0x0217,"SECOND"); duration();
	numbers(0x02FF,"THREE",3);
	b.op(0x09C1); b.pI8(0);
	numbers(0x0302,"FOUR",4);
	numbers(0x0308,"SIX",6);
	wait(); wait(); wait();
	numbers(0x0303,"FOUR",4); wait();
	label(0x0384,"DEST"); b.pShortStr("NAME"); duration(); wait();
	label(0x0217,"TITLE"); duration();
	label(0x0217,"HIDDEN"); duration();
	label(0x03D6,"hidden"); label(0x03D6,"title");
	numbers(0x02FF,"THREE",3); b.op(0x03EB); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	vm.setGlobalInt(36,99);
	assert(vm.startThread(0)>=0);
	const auto& hud=vm.missionHud();
	vm.update(16);
	char result[32];
	for (int i=0;i<8;++i) {
		const int32_t word=vm.globalInt(i*4);
		memcpy(result+i*4,&word,4);
	}
	assert(!memcmp(result,"abcdefghdefghijkabcdefghdefghijk",32));
	assert(vm.globalInt(32)==25 && !vm.globalInt(36));
	assert(!strcmp(hud.big.key,"FIRST") && !strcmp(vm.brief(0),"-2 -1 0"));
	vm.update(125);
	assert(!strcmp(hud.big.key,"SECOND") && hud.big.remaining==75);
	assert(hud.small.count==4 && !*vm.brief(1));
	vm.update(75);
	assert(!hud.big.active() && hud.small.count==6 && hud.small.remaining==100);
	assert(!strcmp(vm.brief(0),"-2 -1 0 1 2 3") && !strcmp(vm.brief(1),"-2 -1 0"));
	vm.update(1);
	assert(hud.small.count==4 && !strcmp(vm.brief(0),"-2 -1 0 1"));
	vm.update(1);
	assert(!strcmp(vm.brief(0),"Go to Ganton") && !strcmp(vm.brief(2),"-2 -1 0 1 2 3"));
	char out[32];
	hud.small.format("~a~ ~a~","Ganton",out,sizeof out);
	assert(!strcmp(out,"Ganton ~a~"));
	hud.small.format("~a~","Ganton",out,4);
	assert(!strcmp(out,"Gan"));
	vm.update(1);
	assert(!hud.big.active() && !hud.small.active() && !hud.titles.count && !hud.subtitles.count);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(!*vm.brief(0));
	puts("PASS extended HUD messages, briefs, formatted widths and aliased string concatenation");
}

static void testActorMovementAndGroup() {
	struct MotionHost : scm::Host {
		scm::Combat combat{};
		float x[2]{},z[2]{},yaw[2]{};
		bool hold[2]{},wet=true;
		int cash=0,ducks=0;
		bool doesCharExist(int h) override { return h==1 || h==100 || h==101; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		int actorType(int h) override { return h==100 ? 4 : 5; }
		void setCharMoney(int h,int n) override { assert(h==100); cash=n; }
		scm::Combat* actorCombat(int h) override { return h==100 ? &combat : nullptr; }
		void toggleDuck(int h,bool on) override { assert(h==100); ducks+=on; }
		void actorPolicy(int h,int op,bool on) override {
			assert((h==100 || h==101) && op==0x0816); hold[h-100]=on;
		}
		bool getCharPos(int h,float& a,float& b,float& c) override {
			if (h!=100 && h!=101) return false;
			a=x[h-100]; b=0; c=z[h-100]; return true;
		}
		void setCharPos(int h,float a,float,float c) override {
			assert(h==100 || h==101); x[h-100]=a; z[h-100]=c;
		}
		void setCharHeading(int h,float angle) override { yaw[h-100]=angle; }
		bool climbTarget(int h,float& a,float& b,float& c) override {
			assert(h==100); a=3; b=0; c=2; return true;
		}
		bool charInWater(int h) override { return h==101; }
		bool swimSurface(float,float,float& level) override { level=1.1f; return wet; }
	} host;
	Builder b;
	auto one=[&](int op,int actor) { b.op(op); b.pI8(actor); };
	auto two=[&](int op,int actor,int value) { one(op,actor); b.pI8(value); };
	auto xyz=[&](float x,float z) { b.pF32(x); b.pF32(0); b.pF32(z); };
	auto status=[&](int h,int op,int off) { one(0x062E,h); b.pI16(op); b.pGlobal(off); };
	auto check=[&](int off) {
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	one(0x03A3,100); check(4);
	b.op(0x03A3,true); b.pI8(101); check(8);
	one(0x03FE,100); b.pI16(350);
	two(0x0856,100,0); two(0x04EB,100,1);
	two(0x0816,100,1); one(0x09BC,100); xyz(1,.9f);
	one(1,0);
	two(0x0856,100,1); two(0x04EB,100,1);
	two(0x0631,0,100); two(0x0631,0,101);
	b.op(0x0615); b.pGlobal(12);
	one(0x07CD,-1); xyz(2,0); b.pF32(90); b.pF32(2);
	two(0x085B,-1,1);
	b.op(0x0616); b.pGlobal(12);
	one(0x087D,0); b.pGlobal(12); status(100,0x0618,44); one(1,0);
	status(100,0x07CD,16); one(1,0);
	status(100,0x07CD,20); one(1,0);
	two(0x078F,100,1); one(0x07E1,101); xyz(6,0); one(1,0);
	status(100,0x078F,24); one(0x0965,101); check(28); one(1,0);
	status(101,0x07E1,32); status(100,0x078F,36);
	one(0x07CD,100); xyz(8,0); b.pF32(0); b.pF32(1); one(1,0);
	status(100,0x07CD,40); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(vm.globalInt(4) && vm.globalInt(8) && host.cash==350 && !host.ducks);
	assert(host.hold[0] && host.x[0]==1 && !host.z[0] && !host.x[1]);
	vm.update(16);
	assert(host.ducks==1 && !host.combat.noDuck && vm.globalInt(44)==4);
	vm.update(250);
	assert(vm.globalInt(16)==1 && host.x[0]==1.5f && host.x[1]==.5f);
	vm.update(250);
	assert(vm.globalInt(20)==7 && host.x[0]==2 && host.yaw[0]==90 && !host.hold[1]);
	vm.update(500);
	assert(host.x[1]==2 && host.hold[1]);
	vm.update(100);
	assert(vm.globalInt(24)==1 && vm.globalInt(28) && host.z[0]>0 && host.x[1]>2);
	host.wet=false;
	vm.update(600);
	assert(vm.globalInt(32)==7 && vm.globalInt(36)==7 && host.x[0]==3 && host.z[0]==2);
	assert(host.x[1]<2.3f);
	vm.entityRemoved(scm::Parent::Char,100);
	vm.update(100);
	assert(vm.globalInt(40)==7 && host.x[0]==3);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("PASS actor movement, money, duck permission and group sequence");
}

static void testStreetVisits() {
	struct Host : scm::Host {
		int walks=0, clip=0, released=0, starts=0;
		float x=3,y=0,heading=0;
		bool ambient=false;
		bool ambientEvents() override { return ambient; }
		bool allowMapBrains() override { return ambient; }
		int nearestIdlePed(float,float,float,float) override { return 100; }
		int actorType(int) override { return 4; }
		void releaseChar(int h) override { assert(h==100); ++released; }
		bool doesCharExist(int h) override { return h==100 || h==101; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		bool getCharPos(int h,float& a,float& b,float& c) override {
			a=x; b=y; c=0; return doesCharExist(h);
		}
		int createChar(int,int,float a,float b,float) override { x=a; y=b; return 100; }
		void setCharHeading(int,float deg) override { heading=deg; }
		int streetFurniture(int model,int task,float,float,float,float,scm::ObjectPose& p) override {
			if ((model && model!=1280) || (task && task!=0x06B0)) return 0;
			p.pos[0]=5; p.basis[1][1]=1;
			return 1280;
		}
		void taskWalk(int h,float a,float b,float,int,int op,int) override {
			assert(h==100 && op==0x074C && a==5 && b==-.42f);
			++walks;
		}
		bool walkActive(int,int op) override { return op==0x074C && walks; }
		void playAnimation(int h,const scm::Animation& a) override {
			assert(h==100); clip=a.task; ++starts;
		}
		float animationCommand(int,int,const char*,float op) override { return clip==op ? 1 : 7; }
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	for (int actor:{100,101}) {
		b.op(0x08A0); b.pI8(actor); b.pF32(2); b.pI16(1280);
		b.pF32(5); b.pF32(0); b.pF32(0); b.pShortStr("BENCH");
	}
	wait(); wait();
	for (int off:{0,4}) {
		b.op(0x091C); b.pF32(5); b.pF32(0); b.pF32(0); b.pF32(2); b.pI16(1280);
		b.pShortStr("BENCH"); b.pGlobal(off); wait();
	}
	b.op(0x061D); b.pF32(3); b.pF32(0); b.pF32(0); b.pF32(-90); b.pF32(360); b.pI8(0); b.pGlobal(8);
	b.op(0x0621); b.pI8(4); b.pI8(0); b.pGlobal(8); b.pI16(0x05C7); b.pGlobal(12); wait();
	for (int off:{16,20}) {
		b.op(0x0642); b.pI8(100); b.pGlobal(8);
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1); b.patchI32(skip,b.pos()); wait();
	}
	b.op(0x061E); b.pGlobal(8); wait(); wait(); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false) && vm.startThread(0)>=0);
	auto tick=[&]{ vm.update(16); };
	tick(); assert(h.walks==1 && !h.starts);
	h.x=5; h.y=-.42f;
	tick(); assert(h.clip==0x06B0 && h.heading==180 && h.starts==1);
	tick(); assert(vm.globalInt(0)==100);
	h.clip=0;
	tick(); assert(vm.globalInt(4)==0);
	tick(); assert(vm.globalInt(12)==100 && h.heading==270);
	tick(); assert(vm.globalInt(16)==1 && h.clip==0x05C7);
	h.x=8;
	tick(); assert(vm.globalInt(20)==0);
	h.ambient=true; h.clip=0;
	vm.update(2100); assert(h.walks==2);
	h.x=5; h.y=-.42f;
	tick(); assert(h.clip==0x06B0);
	h.clip=0;
	tick(); assert(h.released==1);

	// A retained sequence can start at its second task. A missing command
	// must leave the point available to a later spawn.
	h.ambient=false; h.clip=0;
	Builder seq;
	seq.op(0x0615); seq.pGlobal(0);
	seq.op(0x05C7); seq.pI8(-1);
	seq.op(0x06B0); seq.pI8(-1); seq.pI16(700);
	seq.op(0x0616); seq.pGlobal(0);
	seq.op(0x061D); for (int i=0;i<5;++i) seq.pF32(0);
	seq.pGlobal(0); seq.pGlobal(4);
	seq.op(0x061B); seq.pGlobal(0);
	for (int cmd:{0x05BA,0x06B0}) {
		seq.op(0x0621); seq.pI8(4); seq.pI8(0); seq.pGlobal(4); seq.pI16(cmd);
		seq.pGlobal(cmd==0x05BA ? 8 : 12);
	}
	seq.op(1); seq.pI16(2000); seq.op(0x004E);
	assert(vm.openBuffer(seq.buf.data(),seq.pos(),1024,false) && vm.startThread(0)>=0);
	tick(); tick();
	assert(!vm.globalInt(8) && vm.globalInt(12)==100 && h.clip==0x06B0 && !h.heading);
}

static void testMapPointAndBrain() {
	struct ActorHost : scm::Host {
		int decision=0;
		bool doesCharExist(int h) override { return h==100 || h==101; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=2; y=z=0; return doesCharExist(h);
		}
		int charEvent(int h) override { return h==100 ? 9 : -1; }
		void setCharReaction(int h,int id,scm::Reaction r) override {
			assert(h==100 && r==scm::Reaction::Tough);
			decision=id;
		}
	} host;
	Builder b;
	auto one=[&](int op,int h) { b.op(op); b.pI8(h); };
	auto check=[&](int off) {
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	auto use=[&](int h) {
		one(0x08A0,h); b.pF32(3); b.pI8(42);
		b.pF32(0); b.pF32(0); b.pF32(0); b.pShortStr("SHOP");
	};
	auto lookup=[&](const char* key,int off) {
		b.op(0x091C); b.pF32(0); b.pF32(0); b.pF32(0);
		b.pF32(3); b.pI8(42); b.pShortStr(key); b.pGlobal(off);
	};
	b.op(0x0978); b.pI32(65536); b.pGlobal(4);
	one(0x07BC,100); b.pGlobal(4);
	one(0x074F,100); b.pI8(9); check(8);
	one(0x074F,100); b.pI8(-1); check(56);
	one(0x074F,101); b.pI8(-1); check(60);
	one(0x080E,100); b.pGlobal(12);
	one(0x080E,102); b.pGlobal(16);
	one(0x0929,2); b.pI8(42); b.pI8(1); b.pF32(2); b.pI8(3);
	one(0x0977,1); check(20);
	one(0x0A46,3); b.pI8(0);
	b.op(0x0977,true); b.pI8(1); check(24);
	one(0x0A46,3); b.pI8(1); one(0x0977,1); check(28);
	use(100); use(101); one(1,0);
	one(0x09C5,100); check(32); lookup("SHOP",36); lookup("OTHER",40);
	one(0x0A0A,1); b.pI8(0); use(101); one(1,0);
	lookup("SHOP",44); one(0x0A0A,1); b.pI8(1); use(101); one(1,0);
	lookup("SHOP",48); one(1,0); lookup("SHOP",52); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	auto& o=host.objects.slots[0];
	o={}; o.used=o.visible=true; o.health=100; o.model=42; o.pos[0]=2;
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(host.decision && host.decision==vm.globalInt(4));
	assert(vm.globalInt(56)==1 && !vm.globalInt(60));
	assert(vm.globalInt(8) && vm.globalInt(12)==9 && vm.globalInt(16)==-1);
	assert(vm.globalInt(20) && vm.globalInt(24) && vm.globalInt(28));
	vm.update(16);
	assert(vm.globalInt(32) && vm.globalInt(36)==100 && !vm.globalInt(40));
	vm.update(16);
	assert(!vm.globalInt(44));
	vm.update(16);
	assert(vm.globalInt(48)==101);
	vm.entityRemoved(scm::Parent::Object,1);
	vm.update(16);
	assert(!vm.globalInt(52) && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("PASS map attractors, object brain groups and actor events");
}

static void testSpeechAndSocialTasks() {
	struct SocialHost : MockHost {
		float distance=.7f;
		bool ready=true,loaded=true,walking=false,seated=false,otherArea=false;
		bool playing[7]{};
		int samples[7]{},banks[7]{},starts=0,stops=0,clips=0;
		bool spatial[7]{};
		bool doesCharExist(int h) override { return h==1 || h==100 || h==101; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		int charArea(int h) override { return h==100 && otherArea ? 1 : 0; }
		int speechModel(int h) override { return h==100 ? 28 : 7; }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=h==100 ? distance : 0; y=z=0; return doesCharExist(h);
		}
		int passengerCapacity(int h) override { return h==3 ? 2 : 0; }
		int seatOccupant(int,int seat) override { return seat ? 100 : 101; }
		int passengerCar(int h) override { return h==100 && seated ? 3 : 0; }
		bool scriptAudioAvailable() override { return true; }
		bool sampleReady(int,int) override { return ready; }
		bool playVoice(int i,int bank,int sample,const float* pos) override {
			assert(i>=5 && i<7);
			banks[i]=bank; samples[i]=sample; spatial[i]=pos!=nullptr;
			++starts; return playing[i]=true;
		}
		bool voicePlaying(int i) override { return playing[i]; }
		void stopVoice(int i) override { ++stops; playing[i]=false; }
		bool animationLoaded(const char*) override { return loaded; }
		void taskWalk(int h,float,float,float,int,int op,int) override {
			assert(h==100 && op==0x0823); walking=true;
		}
		bool walkActive(int h,int op) override { return h==100 && op==0x0823 && walking; }
		void taskClear(int h) override { if (h==100) walking=false; }
		void playAnimation(int h,const scm::Animation& a) override {
			const char* names[]={"ATM","SEAT_down","RIOT_ANGRY","hndshkca","hndshkcb"};
			assert(clips<5 && !strcmp(a.name,names[clips]));
			if (clips==1) assert(a.ms==1200);
			assert(h==(clips==4 ? 1 : 100));
			++clips;
		}
	} host;
	Builder b;
	auto one=[&](int op,int actor) { b.op(op); b.pI8(actor); };
	auto wait=[&]() { one(1,0); };
	auto status=[&](int off) { one(0x062E,100); b.pI16(0x05C1); b.pGlobal(off); };
	auto contact=[&](int off,bool neg) {
		b.op(0x0A1B,neg); b.pI8(100); b.pI8(1);
		b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	auto greet=[&]() { one(0x0823,100); b.pI8(1); b.pF32(1); b.pI8(2); };
	one(0x0947,101); b.pI16(192); b.pGlobal(4);
	one(0x05C1,100); b.pI16(192); status(8);
	contact(12,false); wait();
	one(0x09F5,1); one(0x0489,100); b.pI8(1);
	one(0x0947,100); b.pI8(75); b.pGlobal(16);
	one(0x09D5,100); b.pI8(75); b.pI8(1); b.pI8(1); b.pI8(1); b.pGlobal(20);
	status(24); contact(28,true); wait();
	one(0x09F5,0); one(0x0489,100); b.pI8(0);
	one(0x09D6,100); b.pI16(2203); b.pI8(0); b.pI8(0); b.pI8(0); wait();
	one(0x09AB,3); b.pI16(192); contact(32,true); wait();
	one(0x05C7,100); one(0x06B0,100); b.pI16(1200); one(0x05C2,100); wait();
	greet(); wait(); wait();
	one(0x05C1,100); b.pI16(192); status(36); wait(); status(40);
	greet(); wait(); one(0x05C1,100); b.pI16(192); one(0x0687,100); status(44); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(vm.globalInt(4)==-1 && vm.globalInt(8)==1 && vm.globalInt(12));
	assert(host.starts==1 && host.banks[5]==456 && host.samples[5]==140 && host.spatial[5]);
	host.otherArea=true;
	vm.update(16);
	assert(vm.globalInt(16)==-1 && vm.globalInt(20)==55 && vm.globalInt(24)==7 && vm.globalInt(28));
	assert(host.stops==1 && host.starts==2 && !host.spatial[5]);
	host.otherArea=false;
	vm.update(16);
	assert(host.stops==2 && host.banks[5]==148 && host.samples[5]==3 && host.spatial[5]);
	vm.entityRemoved(scm::Parent::Char,100);
	assert(host.stops==3);
	host.seated=true;
	vm.update(16);
	assert(host.starts==4 && host.samples[5]==140 && vm.globalInt(32));
	host.seated=false; host.playing[5]=false;
	vm.update(16);
	assert(host.clips==3);
	host.distance=5; host.loaded=false;
	vm.update(16);
	assert(!host.walking && host.clips==3);
	host.loaded=true;
	vm.update(16);
	assert(host.walking);
	host.distance=1; host.ready=false;
	vm.update(16);
	assert(!host.walking && host.clips==5 && vm.globalInt(36)==1);
	host.distance=5;
	vm.update(2000);
	assert(vm.globalInt(40)==7 && host.walking);
	host.ready=true;
	vm.update(16);
	assert(!host.walking && host.clips==5 && host.stops==4 && vm.globalInt(44)==7);
	vm.update(16);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] speech priorities, passenger selection, contact, gestures and greeting cancellation");
}

static void testConversation() {
	struct ChatHost : MockHost {
		int answer = 0, bank = 0, sample = 0;
		bool ready = false, playing[5]{};
		bool doesCharExist(int actor) override { return actor == 100 || actor == 1; }
		bool isCharDead(int actor) override { return !doesCharExist(actor); }
		bool getCharPos(int actor, float& x, float& y, float& z) override {
			if (actor == 1) return MockHost::getCharPos(actor, x, y, z);
			x = 2; y = z = 0;
			return actor == 100;
		}
		int conversationAnswer() override { int value = answer; answer = 0; return value; }
		int speechModel(int actor) override { return actor == 100 ? 192 : -1; }
		bool scriptAudioAvailable() override { return true; }
		bool sampleReady(int, int) override { return ready; }
		bool playVoice(int slot, int b, int s, const float*) override {
			bank = b; sample = s; playing[slot] = true;
			return true;
		}
		bool voicePlaying(int slot) override { return playing[slot]; }
		void stopVoice(int slot) override { playing[slot] = false; }
	} host;
	using Chat = scm::Conversation;
	assert(!scm::VoiceClip::speech(7, 318).bank && !scm::VoiceClip::speech(192, 192).bank);
	assert(scm::VoiceClip::speech(28, 192).bank == 456 && scm::VoiceClip::speech(28, 80).sample == 91);
	for (int dims : {2, 3}) for (int mode : {0, 1, 2}) {
		Builder b;
		b.op((dims == 2 ? 0x00F2 : 0x0104) + mode);
		b.pI8(1); b.pI8(100); b.pF32(2); b.pF32(2);
		if (dims == 3) b.pF32(1);
		b.pI8(0); b.op(1); b.pI8(0);
		scm::Vm vm;
		vm.setHost(&host);
		assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
		for (float z : {0.f, 2.f}) {
			host.pz = z;
			int tid = vm.startThread(0);
			vm.update(16);
			assert(vm.thread(tid)->condResult == (mode != 2 && (dims == 2 || z == 0.f)));
			vm.stopAllThreads();
		}
	}
	host.pz = 0;
	host.ready = true;
	assert(!Chat::hit(128, 124) && !Chat::hit(42, 139));
	for (int choice : {1, 2}) {
		Builder b;
		auto wait = [&] { b.op(1); b.pI8(0); };
		b.op(0x0717); b.pI8(100);
		b.op(0x09A4); b.pShortStr("GF_1A"); b.pShortStr("GF_1C"); b.pShortStr("GF_1B");
		b.pI16(318); b.pI16(249); b.pI16(250);
		b.op(0x09AA); b.pShortStr("GF_1C"); b.pI16(320);
		b.op(0x09AA); b.pShortStr("GF_1B"); b.pI16(319);
		b.op(0x0719);
		b.op(0x089B); b.pI8(100); wait();
		b.op(0x089C); b.pI8(100); b.pI8(0);
		b.op(0x089B); b.pI8(100); wait();
		b.op(0x089C); b.pI8(100); b.pI8(1);
		b.op(0x071A); b.pI8(100); b.pShortStr("GF_1A"); wait();
		wait(); wait(); wait(); wait();
		b.op(0x071A); b.pI8(100); b.pShortStr("GF_1C"); wait();
		b.op(0x08ED); b.pI8(100); wait();
		scm::Vm vm;
		vm.setHost(&host);
		assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
		int tid = vm.startThread(0);
		const auto& c = vm.conversation();
		vm.update(16);
		assert(vm.thread(tid)->condResult);
		vm.update(16);
		assert(!c.visible() && vm.thread(tid)->condResult);
		vm.update(16);
		assert(vm.thread(tid)->condResult);
		host.px = 10;
		vm.update(16);
		assert(!c.visible());
		host.px = 0;
		vm.update(16);
		assert(c.choosing() && !strcmp(c.key(), "GF_1A"));
		assert(host.playing[0] && host.bank == 419 && host.sample == 169);
		host.answer = Chat::hit(choice == 1 ? 60 : 180, 124);
		vm.update(16);
		assert(c.stage == Chat::Reply && c.speaker() == 1);
		assert(host.playing[0] && host.bank == 700 && host.sample == (choice == 1 ? 150 : 147));
		host.playing[0] = false;
		vm.update(900);
		assert(c.stage == Chat::Ending && !strcmp(c.key(), choice == 1 ? "GF_1C" : "GF_1B"));
		assert(host.playing[0] && host.bank == 419 && host.sample == (choice == 1 ? 227 : 212));
		host.playing[0] = false;
		vm.update(3000);
		assert(c.stage == Chat::Done && !c.visible() && vm.thread(tid)->condResult == (choice == 1));
		vm.update(16);
		assert(!c.actor);
	}
	host.ready = false;
	Builder b;
	auto slot = [&](int op) { b.op(op); b.pI8(1); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	slot(0x03CF); b.pI32(33600);
	slot(0x03D0); wait();
	slot(0x03D0); wait();
	slot(0x03D2); wait(); // retained, not played yet
	slot(0x03D1); slot(0x03D2); wait();
	slot(0x03D2); wait();
	slot(0x03D1); slot(0x03D2); wait();
	slot(0x040D); slot(0x03D2); wait();
	slot(0x03CF); b.pI16(7007); wait();
	slot(0x03D0); wait();
	b.op(0x0717); b.pI8(100);
	b.op(0x0A18); b.pShortStr("Q"); b.pShortStr("Y"); b.pShortStr("N");
	b.pI16(7007); b.pI16(7008); b.pI16(7009);
	b.op(0x0A3C); b.pShortStr("Y"); b.pI16(7010);
	b.op(0x0A47);
	b.op(0x09F5); b.pI8(1); wait();
	b.op(0x09C8); wait();
	b.op(0x09F5); b.pI8(0); wait();
	b.op(0x094D); b.pI8(100); wait();
	b.op(0x094E); b.pI8(100); b.pI8(1); wait();
	b.op(0x094F); b.pI8(100); wait();
	wait();
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	int tid = vm.startThread(0);
	vm.update(16);
	assert(!vm.thread(tid)->condResult);
	host.ready = true;
	vm.update(16);
	assert(vm.thread(tid)->condResult);
	vm.update(16);
	assert(!vm.thread(tid)->condResult && !host.playing[1]);
	vm.update(16);
	assert(!vm.thread(tid)->condResult && host.playing[1] && host.bank == 305 && host.sample == 0);
	host.playing[1]=false;
	vm.update(16);
	assert(vm.thread(tid)->condResult);
	vm.update(16);
	assert(!vm.thread(tid)->condResult && host.playing[1]);
	vm.update(16);
	assert(vm.thread(tid)->condResult && !host.playing[1]);
	host.ready = false;
	vm.update(16);
	vm.update(2000);
	assert(vm.thread(tid)->condResult);
	host.ready = true;
	vm.update(16);
	vm.update(16);
	assert(vm.thread(tid)->condResult && !vm.conversation().visible() && !host.playing[0]);
	vm.update(16);
	vm.update(16);
	assert(vm.thread(tid)->condResult && host.playing[0] && host.sample == 7 && !vm.conversation().captions);
	vm.update(16);
	assert(!host.playing[0]);
	host.answer = 1;
	vm.update(16);
	assert(host.playing[0] && host.sample == 8);
	host.playing[0] = false;
	vm.update(900);
	assert(host.playing[0] && host.sample == 10);
	vm.conversationActorRemoved(100);
	assert(!host.playing[0] && !vm.conversation().actor);
}

static void testAngledAreas() {
	// A 3-4-5 edge gives exact integer corners for both width signs.
	const scm::AngledArea left(0,0,8,3,4,2,5,true);
	assert(left.valid() && left.contains(0,0,2) && left.contains(3,4,8));
	assert(left.contains(-4,3,5) && left.contains(-1,7,5));
	assert(!left.contains(-.5f,3.5f,9) && !left.contains(3.5f,.5f,4));
	assert(!left.contains(-4.1f,3,5) && !left.contains(3.1f,4.2f,5));
	const scm::AngledArea right(0,0,0,3,4,0,-5,false);
	assert(right.contains(3.5f,.5f,500) && !right.contains(-.5f,3.5f,0));
	assert(!scm::AngledArea(1,1,0,1,1,0,5,false).valid());

	struct AreaHost : scm::Host {
		int corners=0;
		bool native=false;
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=-.5f; y=3.5f; z=h==104 ? 9.f : 4.f;
			return h>=100 && h<=104;
		}
		int passengerCar(int h) override { return h==101 || h==103 ? 7 : 0; }
		bool charStopped(int h) override { return h>=102; }
		void drawAreaCorner(float x,float y) override {
			const float xy[4][2]={{0,0},{3,4},{-1,7},{-4,3}};
			assert(corners<4 && xy[corners][0]==x && xy[corners][1]==y);
			++corners;
		}
		int extraFires(const scm::FireRegion& r,scm::WorldEffects&) override {
			return native && r.contains(-.5f,3.5f,5);
		}
	} h;
	Builder b;
	auto query=[&](int op,int handle,float width=5,bool draw=false,bool negate=false) {
		const bool xyz=op==0x072E || op==0x08E4 || (op>=0x05FC && op<=0x0601);
		b.op(op,negate);
		if (op!=0x072D && op!=0x072E) b.pI8(handle);
		b.pF32(0); b.pF32(0); if (xyz) b.pF32(8);
		b.pF32(3); b.pF32(4); if (xyz) b.pF32(2);
		b.pF32(width); b.pI8(draw);
		b.op(1); b.pI8(0);
	};
	for (int op=0x05F6; op<=0x0601; ++op)
		for (int id=100; id<=103; ++id) query(op,id);
	query(0x05F6,104,5,true);
	query(0x05FC,104);
	query(0x05F6,99);
	query(0x05F6,100,-5,false,true);
	query(0x08E3,1); query(0x08E4,1); query(0x08E4,1); query(0x08E3,2);
	query(0x072D,0); query(0x072E,0); query(0x072E,0); query(0x072E,0);
	query(0x072D,0); query(0x072D,0,-5); query(0x072E,0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
		return vm.thread(tid)->condResult;
	};
	const bool expected[6][4]={
		{true,true,true,true}, {true,false,true,false}, {false,true,false,true},
		{false,false,true,true}, {false,false,true,false}, {false,false,false,true}
	};
	for (int dim=2; dim<=3; ++dim)
		for (const auto& row : expected) for (bool value : row) assert(tick()==value);
	assert(tick() && h.corners==4);
	assert(!tick()); assert(!tick()); assert(tick());
	auto& o=h.objects.slots[0];
	o.used=true; o.pos[0]=-1; o.pos[1]=7; o.pos[2]=10;
	assert(tick()); assert(!tick());
	o.pos[2]=2;
	assert(tick()); assert(!tick());
	vm.effects.start(-.5f,3.5f,4,1,false,1);
	vm.effects.start(-.5f,3.5f,10,0,false,1);
	assert(tick()); assert(!tick());
	vm.effects.start(-.5f,3.5f,4,0,false,1);
	assert(tick());
	vm.effects.extinguish(-.5f,3.5f,4,1,0);
	assert(!tick());
	vm.effects.clearFires(false);
	char name[]="flame";
	const int fx=vm.effects.create(name,-.5f,3.5f,4,0,false);
	vm.effects.find(fx,false)->playing=true;
	assert(tick()); assert(!tick());
	vm.effects.find(fx,false)->playing=false;
	h.native=true;
	assert(tick());
	vm.update(16);
	assert(!vm.stats().activeThreads && !vm.stats().unknownOpcodes);
	puts("  [PASS] all 16 angled area conditions, signed widths, corners and active flames");
}

static void testPlayerAndMotionQueries() {
	struct QueryHost : scm::Host {
		int health=100, armour=100;
		scm::Parent lock=scm::Parent::Char;
		bool playerTarget(scm::Parent kind,int h) override {
			if (kind==scm::Parent::None) return lock!=scm::Parent::None;
			return lock==kind && h==(kind==scm::Parent::Char ? 100 : 2);
		}
		void increasePlayerLimit(bool a,int n) override { (a ? armour : health)+=n; }
		int playerMaxArmour() override { return armour; }
		void carVelocity(int h,float (&out)[3]) override {
			if (h==7) { out[0]=-4.f; out[1]=2.f; out[2]=.5f; }
		}
		float charSpeed(int h) override { return h==100 ? 3.5f : 0.f; }
		float waterHeight(float x,float y,bool waves) override {
			assert(x==-5 && y==6 && waves);
			return -1.25f;
		}
	} h;
	Builder b;
	auto one=[&](int op,int n) { b.op(op); b.pI8(n); };
	auto pair=[&](int op,int n) { one(op,0); b.pI8(n); };
	auto wait=[&] { one(1,0); };
	pair(0x0298,25); b.pGlobal(0);
	one(0x0806,0); b.pGlobal(4);
	pair(0x055E,12); pair(0x055F,30);
	one(0x055F,1); b.pI8(4);
	one(0x0945,0); b.pGlobal(8);
	one(0x06A2,7); b.pGlobal(12); b.pGlobal(16); b.pGlobal(20);
	one(0x06AC,100); b.pGlobal(24);
	b.op(0x092E); b.pF32(-5); b.pF32(6); b.pI8(1); b.pGlobal(28);
	one(0x06A2,-1); b.pGlobal(32); b.pGlobal(36); b.pGlobal(40);
	one(0x07A7,1);
	one(0x0A0C,0); wait();
	pair(0x0457,100); wait();
	pair(0x0457,101); wait();
	pair(0x0458,2); wait();
	pair(0x0458,2); wait();
	one(0x068C,0); wait();
	one(0x868C,0); wait();
	one(0x0297,0);
	pair(0x0298,25); b.pGlobal(44);
	one(0x0806,0); b.pGlobal(48);
	one(0x0687,1);
	one(0x0A0C,0); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	vm.modelKills.add(25); vm.modelKills.add(25);
	for (int i=1; i<=17; ++i) vm.modelKills.add(i);
	assert(vm.modelKills.count(17)==1);
	vm.modelKills.add(-1);
	vm.modelKills.add(800);
	assert(!vm.modelKills.count(-1) && !vm.modelKills.count(800));
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(tick());
	assert(vm.globalInt(0)==2 && vm.globalInt(4)==19);
	assert(h.health==112 && h.armour==130 && vm.globalInt(8)==130);
	assert(vm.globalFloat(12)==-4 && vm.globalFloat(16)==2 && vm.globalFloat(20)==.5f);
	assert(vm.globalFloat(24)==3.5f && vm.globalFloat(28)==-1.25f);
	assert(!vm.globalFloat(32) && !vm.globalFloat(36) && !vm.globalFloat(40));
	assert(tick()); assert(!tick()); assert(!tick());
	h.lock=scm::Parent::Object;
	assert(tick()); assert(tick());
	h.lock=scm::Parent::None;
	assert(tick()); assert(!tick());
	assert(!vm.globalInt(44) && !vm.globalInt(48));
}

static void testMissionSwitches() {
	struct SwitchHost : scm::Host {
		scm::Combat actor{};
		scm::EntityRules car{};
		bool dead=false;
		bool isCharDead(int h) override { return h!=1 && (h!=100 || dead); }
		scm::Combat* actorCombat(int h) override { return h==100 ? &actor : nullptr; }
		void setCarRules(int h,uint16_t mask,uint16_t bits) override {
			assert(h==7);
			car.set(mask,bits);
		}
		void taskDie(int h,bool immediate) override { assert(h==100 && immediate); dead=true; }
	} h;
	Builder b;
	auto one=[&](int op,int value) { b.op(op); b.pI8(value); };
	auto flags=[&](int v) {
		for (int op : {0x0332,0x087E,0x0946,0x09B5}) { one(op,100); b.pI8(v); }
		for (int op : {0x0957,0x09C4}) { one(op,7); b.pI8(v); }
		one(0x035D,1); b.pI8(v);
		one(0x0879,v); one(0x08A3,v); one(0x096A,!v); one(0x09E6,v);
	};
	one(0x0297,1);
	flags(1);
	one(0x07A7,1); one(0x07A7,100);
	one(1,0);
	one(0x0297,0);
	flags(0);
	one(0x0687,1); one(0x0792,100);
	one(0x0321,100);
	one(1,0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	h.objects.slots[0].used=true;
	h.car.flags=scm::EntityRules::Fire;
	vm.modelKills.add(25); vm.modelKills.add(25);
	const int tid=vm.startThread(0);
	vm.update(16);
	assert(!vm.thread(tid)->faulted && vm.modelKills.count(25)==2);
	const auto& r=vm.rules();
	assert(h.actor.bleeding && h.actor.dropWeapon && h.actor.upperOnly && h.actor.signalAfterKill);
	assert(r.playerCombat.jetpack && h.actor.jetpack && !h.dead && h.objects.slots[0].targetable);
	assert(vm.canStartGangWar() && r.missionGangWars && !r.policeHelis && r.burglary);
	assert(!r.pursuitHeli(6));
	assert(h.car.flags==(scm::EntityRules::Fire|scm::EntityRules::ProvidesCover|scm::EntityRules::PetrolWeakpoint));
	vm.update(16);
	assert(!vm.thread(tid)->faulted && !vm.modelKills.count(25));
	assert(!h.actor.bleeding && !h.actor.dropWeapon && !h.actor.upperOnly && !h.actor.signalAfterKill);
	assert(!r.playerCombat.jetpack && !h.actor.jetpack && h.dead && !h.objects.slots[0].targetable);
	assert(!vm.canStartGangWar() && !r.missionGangWars && r.policeHelis && !r.burglary);
	assert(!r.pursuitHeli(2) && r.pursuitHeli(3) && r.pursuitHeli(6));
	auto ignored=r;
	ignored.policeIgnore=true;
	assert(!ignored.pursuitHeli(4));
	ignored.policeIgnore=false;
	ignored.traffic.emergency=false;
	assert(!ignored.pursuitHeli(5));
	assert(h.car.flags==scm::EntityRules::Fire);
}

static void testRemoteAndFireOpcodes() {
	struct RemoteHost : scm::Host {
		int rc=0, damage=0;
		float carX=3;
		int createCar(int model,float x,float y,float z) override {
			assert(model==441 && x==3 && y==0 && z==0);
			return 2;
		}
		void setCarHeading(int h,float angle) override { assert(h==2 && angle==90); }
		void takeRemote(int h,bool created) override { assert(created==(h==2)); rc=h; }
		int remoteCar() override { return rc; }
		void endRemote() override { rc=0; }
		bool isCarDead(int h) override { return h!=2 && h!=3; }
		bool isCharDead(int h) override { return h!=100; }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=1; y=z=0; return h==100;
		}
		bool getCarPos(int h,float& x,float& y,float& z) override {
			x=carX; y=z=0; return h==2;
		}
		void fireDamage(int owner) override { damage=owner; }
	} h;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto remote=[&](int offset) { b.op(0x0484); b.pI8(0); b.pGlobal(offset); };
	b.op(0x046E); b.pI8(0);
	for (int v : {3,0,0,90}) b.pF32(v);
	b.pI16(441);
	remote(0);
	b.op(0x048A); b.pI8(1);
	b.op(0x04D6); b.pI8(1);
	b.op(0x055D); b.pI8(0); b.pI8(1);
	b.op(0x0325); b.pI8(2); b.pGlobal(4);
	b.op(0x0326); b.pI8(100); b.pGlobal(8);
	b.op(0x0325); b.pI8(2); b.pGlobal(12);
	b.op(0x06C3);
	for (int v : {0,0,0,3}) b.pF32(v);
	b.pGlobal(16);
	b.op(0x04D5);
	for (int v : {1,2,3,1}) b.pF32(v);
	for (int v : {0,0,260,34,-2}) b.pI16(v);
	wait();
	b.op(0x04DB); remote(20);
	b.op(0x0715); b.pI8(0); b.pI8(3); remote(24);
	b.op(0x0786);
	for (int v : {4,4,4,-4,-4,-4}) b.pF32(v);
	b.pGlobal(28);
	b.op(0x055D); b.pI8(0); b.pI8(0);
	wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	vm.update(16);
	assert(!vm.thread(tid)->faulted && vm.globalInt(0)==2);
	assert(vm.rules().controls.rcDetonate && vm.rules().controls.rcContact);
	assert(!vm.rules().player.allows(scm::EntityRules::Fire));
	assert(vm.globalInt(4)>0 && vm.globalInt(4)!=vm.globalInt(12) && vm.globalInt(8)>0);
	assert(!vm.effects.find(vm.globalInt(4),true) && vm.effects.find(vm.globalInt(12),true));
	assert(vm.globalInt(16)==2 && vm.effects.coronaCount==1);
	const auto& c=vm.effects.coronas[0];
	assert(c.r==255 && c.g==34 && c.b==0);
	h.carX=12;
	vm.update(500);
	assert(!vm.thread(tid)->faulted && vm.globalInt(20)==0 && vm.globalInt(24)==3);
	assert(vm.globalInt(28)==1 && vm.effects.attached(-2)->x==12 && h.damage==100);
	assert(vm.rules().player.allows(scm::EntityRules::Fire) && !vm.effects.coronaCount);
	vm.entityRemoved(scm::Parent::Char,100);
	assert(!vm.effects.attached(100));
	vm.update(4500);
	assert(h.damage==-2 && !vm.effects.attached(-2));
}

static void testAimOrders() {
	struct Orders : scm::Host {
		int active=0, calls=0;
		scm::AimOrder order{};
		bool doesCharExist(int actor) override { return actor==100 || actor==1; }
		bool isCharDead(int actor) override { return !doesCharExist(actor); }
		void taskAimOrder(int actor,int op,const scm::AimOrder& q) override {
			assert(actor==100);
			active=op; order=q; ++calls;
		}
		bool walkActive(int actor,int op) override { return actor==100 && op==active; }
		void playAnimation(int actor,const scm::Animation& clip) override {
			assert(actor==100 && clip.task==0x06E3 && !strcmp(clip.name,"Crouch_Roll_R"));
			active=clip.task; ++calls;
		}
		void taskClear(int actor) override { assert(actor==100); active=0; }
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto point=[&]{ b.pF32(10); b.pF32(-5); b.pF32(3); };
	auto walk=[&](int op,int actor) {
		b.op(op); b.pI8(actor); point(); b.pI8(6); b.pF32(3); b.pF32(2); b.pI8(1);
		if (op==0x06C2) { b.pF32(.5f); b.pF32(-.25f); b.pF32(1); }
	};
	auto status=[&](int op) { b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(4); wait(); };
	b.op(0x0615); b.pGlobal(0);
	walk(0x06C2,-1);
	b.op(0x0667); b.pI8(-1); point(); b.pI16(550);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	status(0x06C2); status(0x06C2); status(0x0667);
	b.op(0x0687); b.pI8(100); status(0x0667);
	walk(0x0637,100); wait();
	b.op(0x0713); b.pI8(100); b.pI8(-1); b.pI8(2); point();
	b.pF32(15); b.pI8(1); b.pI8(1); b.pI8(80); wait();
	for (int op:{0x074D,0x07A5}) { b.op(op); b.pI8(100); b.pI8(1); b.pI16(300); wait(); }
	b.op(0x0634); for (int i:{100,1,0,50,80}) b.pI8(i); wait();
	b.op(0x0672); b.pI8(100); b.pI8(3); wait();
	b.op(0x07A3); b.pI8(100); b.pI8(1); b.pF32(8); b.pF32(4); wait();
	b.op(0x06E3); b.pI8(100); b.pI8(1); wait();
	walk(0x0637,100); wait();
	b.op(0x0667); b.pI8(100); b.pF32(NAN); b.pF32(0); b.pF32(0); b.pI8(-1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&](int op) { vm.update(16); assert(!vm.thread(tid)->faulted && h.active==op); };
	const auto& q=h.order;
	tick(0x06C2);
	assert(q.actor==1 && q.moving && !q.fire && q.mode==6 && q.radius==2 && q.point[1]==-5);
	assert(q.offset[0]==.5f && q.offset[1]==-.25f && q.offset[2]==1 && vm.globalInt(4)==1);
	tick(0x06C2); assert(h.calls==1);
	h.active=0;
	tick(0x0667); assert(q.ms==550 && !q.fire && !q.actor && vm.globalInt(4)==1);
	tick(0); assert(vm.globalInt(4)==7);
	tick(0x0637); assert(q.fire && q.moving && q.actor==1);
	tick(0x0713); assert(!q.actor && q.car==2 && q.radius==15 && q.mode==80 && q.fire);
	for (int op:{0x074D,0x07A5}) { tick(op); assert(q.actor==1 && q.ms==300 && q.fire); }
	tick(0x0634); assert(q.ms==-1 && q.actor==1);
	tick(0x0672); assert(q.car==3 && !q.actor);
	tick(0x07A3); assert(q.moving && !q.fire && q.radius==4);
	tick(0x06E3);
	tick(0x0637); tick(0x0637); assert(h.calls==11);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] NPC orders, long operands, sequence waiting, cancellation and invalid coordinates\n");
}

static void testCombatOpcodes() {
	struct CombatHost : scm::Host {
		bool doesCharExist(int h) override { return h == 1 || h == 100; }
		scm::Combat state{};
		int task=0;
		scm::Combat* actorCombat(int h) override { return h==100 ? &state : nullptr; }
		bool shooting(int h) override { return h==100 && task==0x0668; }
		bool walkActive(int h,int op) override { return h==100 && op==task; }
		bool isCharDead(int h) override { return h!=100 && h!=1; }
		void taskAim(int h,int target,int ms) override {
			assert(h==100 && target==1 && ms==400);
			task=0x0635;
		}
		void taskShootPoint(int h,float x,float y,float z,int ms) override {
			assert(h==100 && x==-8 && y==4 && z==9 && ms==-1);
			task=0x0668;
		}
		void taskClear(int h) override { assert(h==100); task=0; }
	} h;
	Builder b;
	auto pair=[&](int op,int actor,int value) { b.op(op); b.pI8(actor); b.pI16(value); };
	auto wait=[&] { b.op(1); b.pI8(0); };
	pair(0x02E2,100,130);
	pair(0x07DD,100,100);
	pair(0x081A,100,2);
	pair(0x081A,100,-1);
	pair(0x07FE,100,6); b.pI8(2);
	pair(0x054A,100,0);
	pair(0x06AB,100,1);
	pair(0x06AB,1,1);
	pair(0x06AB,99,0);
	pair(0x0501,0,1);
	b.op(0x0615); b.pGlobal(0);
	pair(0x0635,-1,1); b.pI16(400);
	b.op(0x0668); b.pI8(-1); b.pF32(-8); b.pF32(4); b.pF32(9); b.pI8(-1);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	pair(0x062E,100,0x0635); b.pGlobal(4);
	b.op(0x82E0); b.pI8(100); wait();
	pair(0x062E,100,0x0668); b.pGlobal(8);
	b.op(0x02E0); b.pI8(100); wait();
	b.op(0x0687); b.pI8(100);
	pair(0x054A,100,1);
	pair(0x06AB,1,0);
	pair(0x0501,0,0);
	b.op(0x02E0); b.pI8(100); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(tick() && h.task==0x0635 && vm.globalInt(4)==1);
	assert(h.state.accuracy==101 && h.state.delay(60)==15 && h.state.firstMove()==1);
	assert(h.state.nextMove(1)==-1);
	auto style=h.state;
	for (unsigned mask=0;mask<8;++mask) {
		style.moves=mask;
		unsigned used=0;
		for (int step=style.firstMove(); step>=0; step=style.nextMove(step)) {
			assert(step<3 && !(used & (1u<<step)));
			used|=1u<<step;
		}
		assert(used==(mask ? mask : 7));
	}
	assert(h.state.hideWeapon && h.state.protectedInCar && vm.rules().playerCombat.hideWeapon);
	assert(vm.rules().controls.driveBy);
	h.task=0;
	assert(tick() && h.task==0x0668 && vm.globalInt(8)==1);
	assert(!tick() && !h.task && !h.state.protectedInCar && !vm.rules().playerCombat.hideWeapon);
	assert(!vm.rules().controls.driveBy);
}

static void testRailBoat() {
	struct RailHost : scm::Host {
		int finished=0, actions=0;
		void finishTrains(int h,bool destroy) override {
			assert(h==0 || h==7);
			finished+=1<<((h ? 2 : 0)+destroy);
		}
		int caboose(int h) override { return h==7 ? 8 : -1; }
		bool trainDerailed(int h) override { return h==7; }
		bool trainClockwise(int h) override { return h==7; }
		bool trainStation(int h,bool skip) override {
			assert(h==7);
			if (skip) actions|=1;
			return false;
		}
		void trainStops(int h,bool on) override { assert(h==7 && on); actions|=2; }
		void boatGoto(int h,float x,float y,float z) override {
			assert(h==4 && x==5 && y==-8 && z==3); actions|=4;
		}
		void boatCruise(int h,float speed) override { assert(h==4 && speed==6); actions|=8; }
		void boatAnchor(int h,bool on) override { assert(h==4 && on); actions|=16; }
		void boatStop(int h) override { assert(h==4); actions|=32; }
	} h;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	b.op(0x06DE); b.pI8(7); b.pGlobal(0);
	b.op(0x06DE); b.pI8(-1); b.pGlobal(4);
	b.op(0x0981); b.pI8(7); wait();
	b.op(0x89E3); b.pI8(7); wait();
	b.op(0x8A06); b.pI8(7); wait();
	b.op(0x0A07); b.pI8(7);
	b.op(0x09CF); b.pI8(7); b.pI8(1);
	b.op(0x0A45); b.pF32(.5f);
	b.op(0x0A45); b.pF32(-1);
	b.op(0x02D3); b.pI8(4); b.pF32(5); b.pF32(-8); b.pF32(3);
	b.op(0x02DB); b.pI8(4); b.pF32(6);
	b.op(0x0323); b.pI8(4); b.pI8(1);
	b.op(0x02D4); b.pI8(4);
	b.op(0x07BD); b.pI8(0); // invalid handle must never select all trains
	b.op(0x07BD); b.pI8(7);
	b.op(0x07BE); b.pI8(7);
	b.op(0x06D9); b.op(0x06DA); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(tick() && vm.globalInt(0)==8 && vm.globalInt(4)==-1);
	assert(!tick());
	assert(tick());
	tick();
	assert(h.actions==63 && h.finished==15 && vm.rules().railResistance==.5f);
}

static void testPresentation() {
	using P=scm::Presentation;
	struct FxHost : scm::Host {
		bool zone=false,played=false,inCar=true;
		int channel=3;
		bool isPlayerInAnyCar() override { return inCar; }
		int radioChannel() override { return channel; }
		void setRadioChannel(int n) override { channel=n; }
		int getIntStat(int stat) override { assert(stat==326); return 8; }
		void switchAudioZone(const char* key,bool on) override {
			assert(!strcmp(key,"OTB")); zone=on;
		}
		bool scriptAudioAvailable() override { return true; }
		bool sampleReady(int,int) override { return true; }
		bool playVoice(int slot,int bank,int sample,const float* pos) override {
			const auto clip=scm::VoiceClip::event(1032);
			assert(slot==5 && bank==clip.bank && sample==clip.sample);
			played=pos && pos[0]==1 && pos[1]==2 && pos[2]==3;
			return true;
		}
		float soundLevel(int actor,float x,float y,float z) override {
			assert(actor==1 && x==1 && y==2 && z==3);
			return 37.5f;
		}
	} h;
	Builder b;
	auto one=[&](int op,int value) { b.op(op); b.pI8(value); };
	auto wait=[&]{ one(1,0); };
	auto xyz=[&]{ b.pF32(1); b.pF32(2); b.pF32(3); };
	b.op(0x015D); b.pF32(.5f);
	one(0x03FD,0); b.pI8(2);
	one(0x052C,0); b.pI16(500);
	one(0x08FD,1); one(0x08B1,1); one(0x08B2,0);
	one(0x032A,3); one(0x09EC,1);
	b.op(0x09EF); b.pI16(411); b.pF32(6); b.pF32(2); b.pF32(30);
	b.op(0x0A39); b.pGlobal(0);
	one(0x09AD,1); b.op(0x0A39); b.pGlobal(4);
	b.op(0x0834); b.pF32(.12f); b.pF32(-.03f);
	one(0x099C,2); b.pF32(500); b.pF32(3);
	one(0x043C,1);
	b.op(0x0917); b.pShortStr("OTB"); b.pI8(1);
	b.op(0x051E); b.pGlobal(8);
	b.op(0x0A26); b.op(0x051E); b.pGlobal(12);
	b.op(0x018C); xyz(); b.pI16(1032);
	one(0x0855,1); xyz(); b.pGlobal(16);
	b.op(0x099D); wait();
	one(0x08B2,1); b.op(0x099D); wait();
	b.op(0x09F0); one(0x08B2,0); one(0x03FD,0); b.pI8(0);
	b.op(0x0917); b.pShortStr("OTB"); b.pI8(0);
	b.op(0x0A26); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	auto tick=[&](int ms) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	auto& fx=vm.presentation();
	assert(tick(16) && fx.vision==P::Night && fx.haze && fx.drunk==255 && fx.zoom==3);
	assert(fx.fixedCollision && fx.tweak.model==411 && fx.tweak.altitude==2 && fx.tweak.distance==6);
	assert(fabsf(fx.tweak.angle-.523599f)<.001f && fx.pattern==2 && fx.amplitude==3 && fx.bumpMs==280);
	assert(fx.scaled(P::Player,1)==0 && fx.scaled(P::Actors,1)==0);
	assert(fx.scaled(P::Player,1)==1 && fx.scaled(P::Actors,3)==2);
	assert(fx.steer(128)==0 && fx.steer(-128)==0 && fx.steer(0)==128 && fx.steer(0)==-128);
	assert(fx.musicVolume(64,31)==0 && fx.musicVolume(64,0)==64);
	assert(vm.globalInt(0)==2 && vm.globalInt(4)==1 && vm.globalInt(8)==3 && vm.globalInt(12)==8);
	assert(h.zone && h.played && vm.globalFloat(16)==37.5f);
	assert(!tick(300) && fx.vision==P::Infrared && !fx.bumpMs && fx.shakeMs==200);
	h.inCar=false; h.channel=4;
	tick(200);
	assert(!h.zone && h.channel==4 && fx.vision==P::Normal && !fx.shakeMs && !fx.tweak.model);
	assert(fx.steer(-128)==-128 && !vm.stats().stubbedOpcodes);
	vm.stopAllThreads();
	assert(!fx.haze && !fx.drunk && fx.zoom==-1 && fx.scale==256 && fx.musicVolume(64,31)==64);
}

static void testTripSkip() {
	struct TripHost : scm::Host {
		int car=2,loads=0,moves=0;
		bool accept=false,ready=false;
		bool doesCarExist(int h) override { return h==7; }
		bool isPlayerInAnyCar() override { return car!=0; }
		bool isPlayerInCar(int h) override { return car==h; }
		bool tripPressed() override { return accept; }
		bool prepareTrip(const scm::TripSkip& s) override {
			++loads;
			if (s.phase==scm::TripSkip::Restoring) return true;
			assert(s.x==123 && s.y==34 && s.z==5);
			return ready;
		}
		void finishTrip(const scm::TripSkip& s) override {
			assert(ready && s.heading==90 && (!s.car || car==s.car));
			++moves;
		}
	} host;
	Builder b;
	auto offer=[&](int op) {
		b.op(op); b.pF32(123); b.pF32(34); b.pF32(5); b.pF32(90);
		if (op==0x09E0 || op==0x0A35) b.pI8(7);
	};
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto check=[&](int op,int off,bool neg=false) {
		b.op(op,neg); b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1); b.patchI32(skip,b.pos());
	};
	offer(0x0A35); wait();
	check(0x09FA,0); check(0x09FA,4); wait();
	check(0x09FA,8,true); wait();
	check(0x0A36,12,true); wait();
	check(0x0A36,16); check(0x0A36,20,true);
	b.op(0x016A); b.pI8(0); b.pI8(1); b.op(0x004E);
	auto ordinary=b.pos();
	offer(0x09AF); b.op(0x00D8); b.op(0x004E);
	auto cancel=b.pos();
	offer(0x09E0); wait(); b.op(0x0951); b.op(0x004E);
	auto timeout=b.pos();
	offer(0x0950); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	vm.returnedFromMenu();
	host.accept=true;
	vm.update(16);
	assert(!vm.tripOffered() && !vm.tripBusy() && vm.globalInt(0) && vm.globalInt(4));
	host.car=7;
	vm.update(16);
	assert(vm.tripBusy() && vm.globalInt(8));
	vm.update(2500);
	assert(vm.tripLoading() && vm.fade().alpha==31 && !host.moves && vm.globalInt(12));
	vm.update(16);
	assert(vm.tripLoading() && host.loads==1 && !host.moves);
	host.ready=true;
	vm.update(16);
	assert(!vm.tripLoading() && host.moves==1 && vm.fade().alpha==31);
	vm.update(16);
	assert(vm.globalInt(16) && vm.globalInt(20) && !vm.fade().alpha);
	assert(vm.startThread(ordinary)>=0);
	vm.update(16); vm.update(16); vm.update(2500); vm.update(16);
	assert(host.moves==2 && vm.fade().active());
	vm.update(1500);
	assert(!vm.fade().alpha);
	assert(vm.startThread(cancel)>=0);
	vm.update(16); vm.update(16); vm.update(500);
	assert(!vm.tripBusy() && !vm.fade().alpha && host.moves==2);
	host.ready=false;
	assert(vm.startThread(timeout)>=0);
	vm.update(16); vm.update(16); vm.update(2500);
	for (int i=0;i<181;++i) vm.update(16);
	vm.update(500);
	assert(!vm.tripBusy() && !vm.fade().alpha && host.moves==2);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Trip eligibility, menu edges, preload, scripted fade, cancellation and timeout\n");
}

static void testShopPrices() {
	// WARDROBE and CLOTHES compare flag 1 with a clothing type, TATTOO uses flag 0.
	auto checkExtra=[](const char* section,uint32_t id,uint32_t first,uint32_t second) {
		Builder code;
		code.op(0x075D); code.pShortStr(section);
		for (int flag=0;flag<3;++flag) {
			code.op(0x0783); code.pI32(id); code.pI8(flag); code.pGlobal(4*flag);
		}
		code.op(0x004E);
		scm::Vm shop;
		assert(shop.openBuffer(code.buf.data(),code.pos(),1024,false));
		const int thread=shop.startThread(0);
		shop.update(16);
		assert(!shop.thread(thread)->faulted);
		assert(uint32_t(shop.globalInt(0))==first && uint32_t(shop.globalInt(4))==second);
		assert(!shop.globalInt(8));
	};
	const auto key=scm::Clothes::key;
	checkExtra("clothes",key("tshirtilovels"),key("tshirt"),0);
	checkExtra("haircuts",key("hairblond"),key("head"),1);
	checkExtra("tattoos",key("4weed"),4,key("-"));
	checkExtra("weapons",key("pistol"),30,0);
	checkExtra("food",key("pizzalow"),0,0);
	checkExtra("carmods",1036,0,0);
	checkExtra("haircuts",key("missing"),0,0);

	struct Buyer : scm::Host {
		int money=10,meals=0;
		float spent=0;
		int getMoney() override { return money; }
		void addMoney(int n) override { money+=n; }
		void eatShopMeal(int,bool) override { ++meals; }
		float getFloatStat(int id) override { assert(id==20); return spent; }
		void setFloatStat(int id,float value) override { assert(id==20); spent=value; }
	} h;
	Builder b;
	const auto pizza=scm::Clothes::key("pizzalow");
	auto price=[&](int off) { b.op(0x0761); b.pI32(pizza); b.pGlobal(off); };
	auto set=[&](int value) { b.op(0x08C8); b.pI32(pizza); b.pI8(value); };
	auto buy=[&] { b.op(0x0790); b.pI32(pizza); };
	b.op(0x075D); b.pShortStr("FoOd"); price(0);
	b.op(0x075D); b.pShortStr("UNKNOWN"); price(4);
	b.op(0x075E); b.pShortStr("FDpiza");
	set(20); buy(); set(7); set(-1); price(8); buy();
	set(0); price(12); buy();
	b.op(0x08C9); b.pI32(pizza); price(16); buy();
	set(8); b.op(0x00D8); b.op(0x075D); b.pShortStr("food"); price(20);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(vm.globalInt(0)==2 && !vm.globalInt(4) && vm.globalInt(8)==7 && !vm.globalInt(12));
	assert(vm.globalInt(16)==2 && vm.globalInt(20)==2 && h.money==1 && h.spent==9 && h.meals==3);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Price sections, replacement, zero prices, affordability and reset\n");
}

static void testShopPurchases() {
	struct Buyer : scm::Host {
		int money=12,hp=35,builds=0,car=0,armour=0;
		float stats[80]{};
		scm::Clothes worn{};
		scm::CarMods mods{};
		int getMoney() override { return money; }
		void addMoney(int amount) override { money+=amount; }
		int getPlayerHealth() override { return hp; }
		void setPlayerHealth(int value) override { hp=value; }
		void setFloatStat(int stat,float value) override { assert(unsigned(stat)<80); stats[stat]=value; }
		float getFloatStat(int stat) override { assert(unsigned(stat)<80); return stats[stat]; }
		void buildClothes(const scm::Clothes& c) override { worn=c; ++builds; }
		int getPlayerCarHandle() override { return car; }
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo v;
			if (h==1) v.model=411;
			return v;
		}
		scm::CarMods* carMods(int h) override { return h==1 ? &mods : nullptr; }
		void addArmour(int actor,int n) override { assert(actor==1); armour+=n; }
	} h;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto load=[&](const char* name) { b.op(0x075E); b.pShortStr(name); };
	auto item=[&](int i) { b.op(0x0760); b.pI8(i); b.pGlobal(0); };
	auto buy=[&] { b.op(0x0790); b.pGlobal(0); wait(); };
	auto query=[&] {
		b.op(0x0761); b.pGlobal(0); b.pGlobal(4);
		b.op(0x078C); b.pGlobal(0); b.u8(scm::PARAM_GLOBAL_SHORT_STR); b.u16(8);
	};
	load("FDpiza"); item(0); query(); buy();
	item(3); query(); buy(); buy();
	b.op(0x087C); query(); buy();
	load("barbers"); item(11); query(); buy(); buy();
	load("CSchp"); item(1); buy();
	load("tattoo"); item(0); buy();
	load("carmod1"); item(13); query(); buy(); buy();
	item(24); buy();
	load("ammun1"); item(5); query(); buy();
	item(-1); query(); buy();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	auto check=[&](const char* key,int price) {
		const int32_t text[]={vm.globalInt(8),vm.globalInt(12)};
		assert(vm.globalInt(4)==price && !strcmp((const char*)text,key));
	};
	tick(); check("PIZLOW",2);
	assert(h.money==10 && h.hp==55 && h.stats[20]==2 && h.stats[21]==20);
	tick(); check("PIZHEAL",10);
	assert(h.money==0 && h.hp==95 && h.stats[20]==12 && h.stats[21]==20);
	tick(); assert(h.money==0 && h.hp==95 && h.stats[20]==12);
	h.money=500;
	tick(); check("",0); assert(h.money==500 && h.hp==95 && !vm.globalInt(12));
	tick(); check("HIGHFAD",150);
	assert(h.money==350 && h.stats[31]==150 && h.worn.parts[1].texture==scm::Clothes::key("highfade"));
	tick(); assert(h.money==200 && h.stats[64]==20 && h.stats[25]==20 && h.stats[66]==20);
	tick(); assert(h.money==190 && h.stats[14]==10 && h.worn.parts[0].texture==scm::Clothes::key("vestblack"));
	tick(); assert(h.money==145 && h.stats[30]==45 && h.worn.parts[4].texture==scm::Clothes::key("4rip"));
	assert(h.builds==4 && h.worn.parts[1].texture==scm::Clothes::key("highfade"));
	h.money=1000;
	tick(); check("BMBSM",200); assert(h.money==1000 && !h.stats[16]);
	h.car=1;
	tick(); assert(h.money==800 && h.stats[16]==200 && h.mods.fitted[8]==10);
	tick(); assert(h.money==800 && h.stats[16]==200);
	tick(); check("ARMOUR",200); assert(h.money==600 && h.armour==100 && h.stats[13]==200);
	tick(); check("",0); assert(h.money==600 && !vm.stats().stubbedOpcodes);
}

static void testShoppingPanels() {
	const scm::ShopItem* stock[40]{};
	for (int branch=1;branch<=3;++branch) {
		const int model=branch==1 ? 492 : branch==2 ? 567 : 562;
		const int n=scm::Vm::workshopParts(branch,model,stock,40);
		assert(n>3 && n<40);
		for (int i=0;i<n;++i) {
			assert(stock[i]->kind==scm::ShopItem::Upgrade && stock[i]->price>0);
			for (int j=0;j<i;++j) assert(stock[i]->id!=stock[j]->id);
		}
		assert(!scm::Vm::workshopParts(branch%3+1,model,stock,40));
	}
	assert(!scm::Vm::workshopParts(1,481,stock,40));
	assert(scm::Vm::stockAt(scm::Vm::shopByName("cArMoD2"),65));
	assert(!scm::Vm::stockAt(scm::Vm::shopByName("carmod2"),66));
	assert(!scm::Vm::stockAt(nullptr,0));
	scm::ScriptMenu grid{};
	grid.count=1;
	grid.width=640;
	grid.grid=true;
	assert(grid.hit(232,135)==126 && grid.hit(252,135)==-1);
	grid.selected=111;
	grid.move(16);
	assert(grid.selected==15);
	grid.disabledHigh=uint64_t(1)<<62;
	assert(!grid.enabled(126) && grid.enabled(62));
	struct MenuHost : scm::Host {
		int x=0,y=0,primary=3,secondary=5;
		bool tap=false;
		bool panelTap(int& px,int& py) override {
			if (!tap) return false;
			px=187; py=147;
			return true;
		}
		bool confirm=false;
		void readSticks(int,int32_t& a,int32_t& b,int32_t&,int32_t&) override { a=x; b=y; }
		bool isButtonPressed(int,int key) override { return key==16 && confirm; }
		void changeCarColour(int car,int a,int b) override {
			assert(car==2);
			if (a>=0) primary=a;
			if (b>=0) secondary=b;
		}
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto panel=[&](int op,int offset) {
		b.op(op); b.pShortStr("TITLE"); b.pF32(20); b.pF32(40); b.pF32(300);
		for (int n:{2,1,1,0}) b.pI8(n);
		b.pGlobal(offset);
	};
	auto command=[&](int op,int offset){ b.op(op); b.pGlobal(offset); };
	auto label=[&]{ b.op(0x07B0); b.u8(scm::PARAM_GLOBAL_SHORT_STR); b.u16(12); };
	b.op(0x075E); b.pShortStr("FDpiza"); command(0x075F,0);
	b.op(0x0760); b.pI8(0); b.pGlobal(4);
	command(0x0783,4); b.pI8(0); b.pGlobal(8); label();
	b.op(0x0760); b.pI8(-1); b.pGlobal(20); wait();
	b.op(0x087C); label(); command(0x075F,0); wait();
	b.op(0x075E); b.pShortStr("CARMOD3"); command(0x075F,0);
	b.op(0x0760); b.pI8(88); b.pGlobal(4);
	b.op(0x0783); b.pI16(1036); b.pI8(0); b.pGlobal(52);
	b.op(0x0783); b.pI16(1036); b.pI8(1); b.pGlobal(56);
	panel(0x08D4,24);
	command(0x08DB,24); b.pI8(0); b.pShortStr("NAME");
	for (int i=0; i<12; ++i) b.pShortStr(i<3 ? "ITEM" : "");
	command(0x08D6,24); b.pI8(1); b.pI8(2);
	command(0x09DB,24); b.pI8(1); b.pI16(100);
	command(0x08EE,24); b.pI8(1); b.pI8(0); b.pShortStr("PRICE"); b.pI8(9);
	command(0x08EF,24); b.pI8(1); b.pI8(2); b.pShortStr("COST"); b.pI8(5); b.pI8(7);
	command(0x08D9,24); b.pI8(1); b.pI8(0);
	command(0x0A23,24); b.pI8(2); b.pI8(1); wait();
	command(0x08D7,24); b.pGlobal(28); wait();
	command(0x08D8,24); b.pGlobal(32); wait();
	command(0x08D8,24); b.pGlobal(32); command(0x090E,24); b.pI8(0); wait();
	panel(0x0964,36); panel(0x08D4,40); wait();
	command(0x0A23,36); b.pI8(126); b.pI8(1);
	command(0x08D7,36); b.pGlobal(44);
	command(0x0A22,36); b.pI8(2); b.pI8(1); b.pGlobal(44);
	command(0x0A22,36); b.pI8(2); b.pI8(0); b.pI8(64);
	command(0x08DB,40); b.pI8(7);
	for (int i=0; i<13; ++i) b.pShortStr("SKIP");
	command(0x08DA,24); command(0x08D7,24); b.pGlobal(48); wait();
	command(0x08DA,36); b.op(0x075E); b.pShortStr("BADNAME"); command(0x075F,0); wait();
	panel(0x08D4,24); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&]{ vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick();
	assert(vm.globalInt(0)==4 && uint32_t(vm.globalInt(4))==scm::Clothes::key("pizzalow"));
	assert(vm.globalInt(8)==0 && vm.globalInt(20)==-1);
	int32_t name[2]={vm.globalInt(12),vm.globalInt(16)};
	assert(!memcmp(name,"FDpiza",7));
	tick(); assert(!vm.globalInt(0) && !vm.globalInt(12) && !vm.globalInt(16));
	tick(); assert(vm.globalInt(0)==89 && vm.globalInt(4)>=1000 && vm.globalInt(4)<=1193);
	assert(!vm.globalInt(52) && !vm.globalInt(56));
	const auto* p=vm.activePanel();
	assert(p && p->selected==0 && p->highlight==4 && !p->enabled(1) && !p->enabled(3));
	const auto& col=p->columns[1];
	assert(col.align==2 && col.width==100 && col.cells[0].numbers[0]==9);
	assert(col.cells[2].count==2 && col.cells[2].numbers[1]==7);
	h.y=128; tick(); assert(vm.globalInt(28)==2);
	h.confirm=true; tick(); assert(vm.globalInt(32)==2);
	tick(); assert(vm.globalInt(32)==-1 && p->selected==0);
	h.y=0; h.confirm=false; tick();
	assert(vm.activePanel()->grid && vm.globalInt(40)==-1);
	h.tap=true; tick(); assert(vm.globalInt(44)==126 && vm.globalInt(48)==-1);
	assert(vm.panel(0)->marked(126) && vm.panel(0)->accepted==126);
	h.tap=false;
	assert(h.primary==64 && h.secondary==126 && vm.panel(0)->grid && !vm.panel(1));
	tick(); assert(!vm.panel(0) && !vm.globalInt(0));
	tick(); assert(vm.activePanel() && !vm.stats().stubbedOpcodes);
	vm.stopAllThreads(); assert(!vm.panel(0));
}

static void testCarryAndPropQueries() {
	struct CarryHost : scm::Host {
		float x=0, goal=0;
		int walk=0;
		bool seated=false;
		void taskWalk(int actor,float gx,float,float,int,int op,int) override {
			assert(actor==1); goal=gx; walk=op;
		}
		bool walkActive(int actor,int op) override { return actor==1 && walk==op; }
		void taskClear(int) override { walk=0; }
		void getPlayerPos(float& px,float& py,float& pz) override { px=x; py=pz=0; }
		bool isPlayerInAnyCar() override { return seated; }
		int getPlayerCarHandle() override { return seated ? 3 : 0; }
		bool getCarPos(int h,float& a,float& b,float& c) override {
			a=x; b=0; c=1; return h==3;
		}
		bool objectInWater(const scm::Object& o) override { return o.pos[2]<0; }
	} h;
	Builder b;
	auto one=[&](int op,int a) { b.op(op); b.pI8(a); };
	auto two=[&](int op,int a,int c) { one(op,a); b.pI8(c); };
	auto wait=[&] { one(1,0); };
	auto near=[&] {
		b.op(0x0866); b.pF32(0); b.pF32(0); b.pF32(0); b.pF32(10); b.pGlobal(0);
	};
	auto vector=[&](int op,int x,int y,int z) {
		one(op,1); b.pF32(x); b.pF32(y); b.pF32(z);
	};
	auto read=[&](int op) {
		one(op,1); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	};
	two(0x08E9,1,1); two(0x08E9,2,1); near();
	two(0x06E2,1,1); b.pI16(100); b.pF32(2); wait(); wait();
	two(0x07C9,1,1); wait();
	one(0x062E,1); b.pI16(0x07C9); b.pGlobal(4); wait();
	two(0x0737,1,1); near(); wait();
	two(0x09A0,1,2); b.pF32(0); b.pF32(0); b.pF32(0);
	b.pI8(34); b.pI8(0); b.pShortStr("NULL"); b.pShortStr("NULL"); b.pI8(-1);
	two(0x0737,1,2); near(); wait();
	two(0x070B,1,1); two(0x0737,1,1); wait();
	two(0x09A1,1,0); two(0x0737,1,2); wait();
	vector(0x0381,3,4,0); read(0x059F); one(0x05A8,1); b.pGlobal(16);
	one(0x0984,1); b.pGlobal(20); one(0x05A3,1); wait();
	vector(0x05A2,10,20,30); vector(0x05A1,80,25,-30); read(0x05A6); wait();
	one(0x05A3,1); wait();
	two(0x0179,1,1); wait(); two(0x023B,1,1); wait();
	two(0x0179,1,1); wait(); two(0x023B,1,1); wait();
	two(0x0897,3,1); wait(); two(0x0897,3,1); wait();
	one(0x04E7,1); wait(); one(0x04E7,1); wait();
	one(0x09A2,1); wait(); wait(); wait();
	one(0x059F,99); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12); wait();
	two(0x07C9,1,2); wait(); one(0x0687,1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(h.createObject(-264,5,0,0)==1 && h.createObject(-4,8,0,0)==2);
	auto* o=h.objects.get(1);
	const int tid=vm.startThread(0);
	auto tick=[&](unsigned ms=16) {
		vm.update(ms); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult;
	};
	tick(); assert(vm.globalInt(0)==1 && h.walk==0x06E2 && h.goal==5);
	tick(100); assert(!h.walk && !o->hand);
	tick(); assert(h.walk==0x07C9);
	o->pos[0]=6; tick(); assert(h.goal==6 && vm.globalInt(4)==1);
	h.x=5;
	assert(tick() && !h.walk && h.objects.held(1,1)==o && vm.globalInt(0)==2);
	assert(tick() && h.objects.held(1,2)==h.objects.get(2) && vm.globalInt(0)==-1);
	assert(!tick() && !o->hand && o->velocity[1]>5 && h.objects.held(1,2));
	assert(!tick() && !h.objects.held(1,2) && h.objects.get(2)->velocity[1]==0);
	assert(!tick() && vm.globalFloat(4)==3 && vm.globalFloat(8)==4 && vm.globalFloat(12)==0);
	assert(vm.globalFloat(16)==5 && vm.globalInt(20)==-264);
	tick(); assert(vm.globalFloat(4)==90 && vm.globalFloat(8)==45 && vm.globalFloat(12)==0);
	o->rotate(0,0,0); o->turn(1);
	assert(fabsf(o->basis[0][2]+.7071f)<.001f && fabsf(o->basis[1][2]-.7071f)<.001f);
	o->frozen=true; assert(tick());
	o->pos[0]=5; o->pos[1]=0; o->pos[2]=1;
	assert(tick()); assert(tick());
	h.seated=true; assert(tick()); assert(!tick());
	assert(tick()); o->pos[0]=50; assert(!tick());
	assert(!tick()); o->pos[2]=-1; assert(tick());
	tick(); assert(!o->collision && !o->stealable && o->removal);
	tick(399); assert(h.objects.get(1)); tick(1); assert(!h.objects.get(1));
	tick(); assert(!vm.globalFloat(4) && !vm.globalFloat(8) && !vm.globalFloat(12));
	h.seated=false; h.x=0; tick(); assert(h.walk);
	tick(); assert(!h.walk && !h.objects.held(1,1));
	assert(!vm.stats().stubbedOpcodes);
}

static void testHoists() {
	using scm::Parent;
	struct Rig : scm::Host {
		float height = 1;
		bool played = false, placedLast = false;
		scm::VehicleInfo carInfo(int h) override {
			return {h==1 ? scm::VehicleInfo::Heli : scm::VehicleInfo::Other};
		}
		bool doesCarExist(int h) override { return h==1 || h==2 || h==CarSlots; }
		bool getCarPos(int h,float& x,float& y,float& z) override {
			x=y=0; z=h==1 ? 8 : height;
			return doesCarExist(h);
		}
		void placeLinked(int h,const scm::ObjectPose& p,int) override {
			if (h==CarSlots) { placedLast=true; return; }
			assert(h==2); height=p.pos[2];
		}
		void playAnimation(int actor,const scm::Animation& a) override {
			played=actor==1 && a.task==0x070A && a.ms==500 && !strcmp(a.name,"LIFT") && !strcmp(a.block,"CARRY");
		}
		bool isButtonPressed(int,int button) override { return button==16; }
	} h;
	// The top bit must survive attachment traversal and a low-slot unlink.
	assert(h.linkCar(h.CarSlots,Parent::Car,1,{},true));
	assert(h.placedLast && h.towing(h.CarSlots,1));
	assert(h.linkCar(2,Parent::Car,1,{},false));
	h.unlinkCar(2);
	assert(h.linked==(UINT64_C(1) << (h.CarSlots-1)));
	h.unlinkCar(h.CarSlots);
	assert(!h.linked);
	h.height=1;
	h.setLiftable(Parent::Car, h.CarSlots, true);
	assert(h.liftCars == (UINT64_C(1) << (h.CarSlots-1)));
	h.setLiftable(Parent::Car, h.CarSlots, false);
	assert(!h.liftCars);
	Builder b;
	auto one=[&](int op,int a) { b.op(op); b.pI8(a); };
	auto wait=[&] { one(1,0); };
	auto query=[&](int op) {
		one(op,1);
		for (int i=0;i<3;++i) b.pGlobal(i*4);
		wait();
	};
	one(0x0788,1); b.pI8(1);
	one(0x08A5,2); b.pI8(1); wait();
	query(0x078B);
	one(0x0789,1); query(0x078B);
	one(0x0788,1); b.pI8(0);
	one(0x0797,1); b.pF32(7);
	one(0x0796,1); b.pGlobal(12); wait();
	query(0x0798);
	one(0x0799,1); one(0x08A5,2); b.pI8(0);
	one(0x0916,2); b.pI8(1); wait();
	query(0x0798);
	one(0x0799,1);
	one(0x070A,1); b.pI8(2);
	for (int i=0;i<3;++i) b.pF32(i);
	b.pI8(24); b.pI8(1); b.pShortStr("LIFT"); b.pShortStr("CARRY"); b.pI16(500); wait();
	one(0x0898,0); b.pI8(1); b.pI8(0);
	for (int op : {0x079D,0x079E,0x07F9,0x07FA}) { b.op(op); wait(); }
	wait();
	one(0x0898,1); b.pI8(0); b.pI8(1); wait(); wait();
	b.op(0x079F); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(h.createObject(-1,0,0,8)==1 && h.createObject(-1,0,0,1)==2);
	const int tid=vm.startThread(0);
	auto tick=[&](unsigned ms=16) { vm.update(ms); assert(!vm.thread(tid)->faulted); };
	tick(); tick();
	assert(vm.globalInt(0)==-1 && vm.globalInt(4)==2 && vm.globalInt(8)==-1 && h.linked);
	assert(fabsf(h.height-1.3f)<.01f);
	tick();
	assert(!h.linked && vm.globalInt(4)==-1);
	tick();
	assert(!h.hoist(Parent::Car,1) && vm.globalFloat(12)==7);
	tick();
	assert(vm.globalInt(0)==2 && vm.globalInt(4)==-1 && vm.globalInt(8)==-1);
	tick(); tick(801);
	assert(vm.globalInt(0)==-1 && vm.globalInt(4)==-1 && vm.globalInt(8)==2);
	assert(!h.attachObject(1,Parent::Object,2,{}));
	tick();
	assert(h.played && h.objects.get(2)->parent==Parent::Char);
	for (int op : {0x079D,0x079E,0x07F9,0x07FA}) {
		tick(); assert(h.inCrane() && h.hoists[0].source==op);
	}
	tick(); assert(h.hoists[0].length==10);
	tick(); tick(); assert(h.hoists[0].length<10);
	tick(); assert(!h.inCrane());
	h.deleteObject(1); h.deleteObject(2);
	assert(!h.hoist(Parent::Object,1) && !h.liftObjects);

	struct ActorRig : Rig {
		bool doesCharExist(int a) override { return a==100; }
		bool isCharDead(int a) override { return a!=100; }
		bool getCharPos(int a,float& x,float& y,float& z) override {
			x=y=0; z=1; return a==100;
		}
	} actors;
	b=Builder{};
	one(0x0788,1); b.pI8(1); wait();
	query(0x078B);
	one(0x0788,1); b.pI8(0);
	one(0x0797,1); b.pF32(6); wait();
	query(0x0798);
	one(0x0799,1); wait();
	vm.setHost(&actors);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(actors.createObject(-1,0,0,8)==1);
	assert(vm.startThread(0)==tid);
	tick(); tick();
	assert(vm.globalInt(0)==100 && vm.globalInt(4)==-1 && vm.globalInt(8)==-1);
	tick(); tick();
	assert(vm.globalInt(0)==-1 && vm.globalInt(4)==100 && vm.globalInt(8)==-1);
	tick();
	assert(!actors.mountFor(100));
	scm::Host::Hoist rope{};
	rope.length=6;
	rope.advance(16);
	rope.x=1;
	rope.advance(16);
	assert(rope.tipX()<.1f && rope.tipX()>0);
	for (int i=0;i<600;++i) {
		rope.advance(16);
		const float dx=rope.tipX()-rope.x;
		assert(fabsf(dx*dx+rope.tipZ()*rope.tipZ()-36)<.001f);
	}
	assert(fabsf(rope.tipX()-1)<.1f);
	rope.x=200;
	rope.advance(16);
	assert(rope.tipX()==200);
}

static void testBeamQueriesAndHelicopters() {
	struct BeamHost : scm::Host {
		scm::ScriptRadar radar;
		int calls=0;
		float z=6;
		scm::ScriptRadar* scriptRadar() override { return &radar; }
		bool getCarPos(int h,float& x,float& y,float& outZ) override {
			x=y=0; outZ=z; return h==1 || h==2;
		}
		bool getCharPos(int h,float& x,float& y,float& outZ) override {
			return getCarPos(h,x,y,outZ);
		}
		bool isCharDead(int) override { return false; }
		bool carAirborne(int h) override { return h==1; }
		float beamHit(scm::Searchlights::Point,scm::Searchlights::Point,
		              scm::Searchlights::Point& normal) override {
			normal={0,0,1}; return .5f;
		}
		void heliControl(int h,int op,float value) override {
			assert(h==1);
			if (op==0x04D0 && value==90) calls|=1;
			if (op==0x04D1 && value==0) calls|=2;
			if (op==0x04DF && value==1) calls|=4;
			if (op==0x0853 && value==7) calls|=8;
		}
		void heliLand(int h,float x,float y,float height,float low,float high) override {
			assert(h==1 && x==2 && y==3 && height==4 && low==5 && high==6); calls|=16;
		}
		void heliView(int h,int actor,int car,float low,float high) override {
			assert(h==1 && actor==-1 && car==2 && low==7 && high==11); calls|=32;
		}
	} h;
	Builder b;
	auto one=[&](int op,int a) { b.op(op); b.pI8(a); };
	auto light=[&](int op) { b.op(op); b.pGlobal(0); };
	auto wait=[&] { one(1,0); };
	b.op(0x06B1);
	for (int n:{0,0,10,0,0,0,1,4}) b.pF32(n);
	b.pGlobal(0);
	light(0x0941); b.pI8(1);
	light(0x0A02); b.pI8(1);
	light(0x06C4); b.pGlobal(4);
	light(0x06C0); b.pI8(1); wait();
	one(0x07A9,1); b.pGlobal(8); wait();
	one(0x07A9,1); b.pGlobal(12); wait();
	light(0x06C0); b.pI8(1); wait();
	light(0x0941); b.pI8(0);
	light(0x06C0); b.pI8(1); wait();
	light(0x06CA); b.pI8(1); b.pI8(2); b.pI8(3);
	b.pF32(0); b.pF32(0); b.pF32(0); wait();
	light(0x06B2);
	one(0x04D0,1); b.pF32(90);
	one(0x04D1,1); one(0x04DF,1); b.pI8(1);
	one(0x0853,1); b.pI8(7);
	one(0x0743,1); for (int i=2;i<=6;++i) b.pF32(i);
	one(0x0780,1); b.pI8(-1); b.pI8(2); b.pF32(7); b.pF32(11);
	one(0x01F3,1); wait();
	one(0x0686,2); wait();
	one(0x0858,0); b.pF32(90); b.pF32(30);
	one(0x0861,0); wait();
	one(0x0861,0); wait();
	one(0x0861,0); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&](unsigned dt=16) { vm.update(dt); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	vm.searchlights.serial=300;
	assert(tick());
	const int handle=vm.globalInt(0),blip=vm.globalInt(4);
	auto* l=vm.searchlights.get(handle);
	assert(l && l->surface && l->spot.z==5 && l->endRadius()==2.5f);
	assert(h.radar.get(blip) && h.radar.get(blip)->handle==handle);
	assert(tick() && vm.globalInt(8)==handle);
	h.z=3;
	assert(!tick() && vm.globalInt(12)==-1);
	assert(!tick());
	assert(tick() && l->fraction==1);
	for (int i=1;i<=3;++i) assert(h.createObject(-1,4,0,10)==i);
	tick();
	assert(l->bulb==3 && h.radar.get(blip)->x==4);
	assert(tick() && h.calls==63 && !h.radar.get(blip));
	assert(h.linkCar(2,scm::Parent::Car,1,{},true));
	assert(tick());
	const float offset[]={0,0,1};
	assert(h.attachChar(1,scm::Parent::Car,1,offset,0,180));
	assert(!tick());
	assert(!tick(250) && h.mountFor(1)->turn==45);
	assert(tick(250) && h.mountFor(1)->turn==90);
	const int extra=h.radar.add(scm::ScriptRadar::Searchlight,301,1,2,3,0);
	vm.stopAllThreads();
	assert(extra && !h.radar.get(extra));
}

static void testVehicleLinksAndSearchlights() {
	struct LinkHost : scm::Host {
		scm::ObjectPose cars[4]{};
		scm::CarMods mods{};
		float force=0;
		bool spin=false;
		float actorX=0;
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=actorX; y=0; z=5; return h==100;
		}
		bool carPose(int h,scm::ObjectPose& pose) override {
			if (h<1 || h>3) return false;
			pose=cars[h]; return true;
		}
		bool getCarPos(int h,float& x,float& y,float& z) override {
			if (h<1 || h>3) return false;
			x=cars[h].pos[0]; y=cars[h].pos[1]; z=cars[h].pos[2]; return true;
		}
		void placeLinked(int h,const scm::ObjectPose& pose,int) override { cars[h]=pose; }
		void releaseLinked(int,const float* impulse,bool turn) override { force=impulse[1]; spin=turn; }
		scm::CarMods* carMods(int h) override { return h==1 ? &mods : nullptr; }
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto pair=[&](int op,int a,int c) { b.op(op); b.pI8(a); b.pI8(c); };
	auto xyz=[&](float x,float y,float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto light=[&](int op,int index) { b.op(op); b.pGlobal(index); };
	pair(0x0683,2,1); xyz(1,2,3); xyz(0,0,90);
	pair(0x096D,1,8); b.pGlobal(0);
	pair(0x096D,1,-1); b.pGlobal(4);
	pair(0x096D,1,0); b.pGlobal(8); wait();
	b.op(0x0684); b.pI8(2); xyz(0,0,5); b.pI8(1); wait();
	pair(0x0939,2,1); xyz(1,0,0); xyz(0,0,0); wait();
	pair(0x0683,2,1); xyz(-1000,9,9); xyz(0,0,0); wait();
	pair(0x0893,2,1); pair(0x07AC,2,3); pair(0x07AB,2,1); wait();
	pair(0x07AC,2,1); pair(0x07AB,2,1); wait();
	b.op(0x06B1); xyz(0,0,10); xyz(0,0,0); b.pF32(1); b.pF32(3); b.pGlobal(12);
	light(0x06B3,12); wait();
	light(0x06B7,12); b.pI8(100); wait();
	light(0x06B7,12); b.pI8(100); wait();
	light(0x06B4,12); xyz(0,0,0); xyz(1,0,0); b.pF32(10); wait(); wait(); wait();
	light(0x06B5,12); xyz(2,3,4); b.pF32(0); wait();
	light(0x06B6,12); b.pI8(100); b.pF32(0); wait();
	light(0x06BF,12); b.pI8(1); b.pF32(0); wait();
	light(0x06B2,12);
	b.op(0x06C1); b.pI8(1); xyz(0,0,-1); xyz(0,0,0); b.pF32(6); b.pF32(1); b.pGlobal(16);
	light(0x06B3,12); wait(); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(100); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	for (auto& car:host.cars) car.rotate(0,0,0);
	auto& cab=host.cars[1];
	auto& child=host.cars[2];
	cab.rotate(0,0,90); cab.pos[0]=10;
	host.mods.fitted[8]=10;
	assert(host.createObject(-1,20,0,0)==1);
	tick();
	assert(vm.globalInt(0)==1009 && vm.globalInt(4)==-1 && vm.globalInt(8)==-1);
	assert(fabsf(child.pos[0]-8)<.01f && fabsf(child.pos[1]-1)<.01f && fabsf(child.heading-180)<.01f);
	assert(!host.linkCar(1,scm::Parent::Car,2,{},false));
	tick(); assert(host.force==5 && host.spin && !host.linked);
	tick(); assert(child.pos[0]==21 && !host.attachObject(1,scm::Parent::Car,2,{}));
	host.deleteObject(1); assert(!host.linked);
	tick(); assert(child.pos[0]==10 && child.pos[2]==0);
	assert(tick() && host.towing(2,1) && child.pos[0]>14);
	assert(!host.linkCar(3,scm::Parent::Car,1,{},true));
	assert(!tick() && !host.linked);
	assert(tick());
	auto* l=vm.searchlights.get(vm.globalInt(12));
	assert(l && l->nearRadius==1 && l->farRadius==3 && !l->contains({0,0,-1}));
	host.actorX=2; assert(tick());
	host.actorX=2.1f; assert(!tick());
	tick(); assert(l->aim.x==0);
	tick(); assert(l->aim.x==1);
	tick(); assert(l->aim.x==0);
	tick(); assert(l->aim.z==4);
	tick(); assert(l->aim.x==host.actorX);
	tick(); assert(l->aim.x==10);
	assert(!tick());
	l=vm.searchlights.get(vm.globalInt(16));
	assert(l && l->origin.z==-1 && l->nearRadius==1 && l->farRadius==6);
	cab.pos[0]=7; tick(); assert(l->origin.x==7);
	vm.entityRemoved(scm::Parent::Car,1);
	assert(!vm.searchlights.get(vm.globalInt(16)));
	for (int i=0;i<4;++i) assert(vm.searchlights.create(host,0,{},{},0,1)>0);
	assert(vm.searchlights.create(host,0,{},{},0,1)==-1);
	vm.stopAllThreads();
	for (auto& slot:vm.searchlights.slots) assert(!slot.handle);
}

static void testSightAndPhotos() {
	struct SightHost : MockHost {
		bool blocked=false;
		int photos=0, masks=0;
		bool doesCharExist(int h) override { return h==1 || h==100; }
		bool isCharDead(int) override { return false; }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=z=0; y=h==1 ? 0 : 5;
			return doesCharExist(h);
		}
		bool seesDead(int h,int type) override { return h==1 && type==6; }
		bool clearSight(const float* a,const float* b,int mask) override {
			if (a[0]==12) {
				assert(b[2]==17 && mask==(1<<masks));
				++masks;
			}
			return !blocked;
		}
		void requestPhoto(bool flag) override { assert(flag); ++photos; }
	} host;
	Builder b;
	int offset=4;
	auto check=[&]() {
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(offset); b.pI8(1);
		b.patchI32(skip,b.pos()); offset+=4;
	};
	auto subject=[&](int op,int h,bool neg=false) { b.op(op,neg); b.pI8(h); check(); };
	b.op(0x00C2); b.pF32(5.5f); b.pF32(5); b.pF32(1); b.pF32(.5f); check();
	b.op(0x00C2,true); b.pF32(0); b.pF32(-2); b.pF32(1); b.pF32(0); check();
	subject(0x02CB,100); subject(0x02CB,101,true); subject(0x02CC,1); subject(0x02CC,2,true);
	b.op(0x0364); b.pI8(100); b.pI8(1); check();
	b.op(0x09ED,true); b.pI8(100); b.pI8(1); check();
	b.op(0x09ED); b.pI8(1); b.pI8(100); check();
	b.op(0x0480); b.pI8(1); b.pI8(6); check();
	for (int i=0;i<5;++i) {
		b.op(0x06BD);
		for (int j=12;j<18;++j) b.pF32(j);
		for (int j=0;j<5;++j) b.pI8(j==i);
		check();
	}
	subject(0x04C5,100,true); subject(0x0833,1,true);
	b.op(0x0A1E); b.pI8(1);
	subject(0x04C5,100); subject(0x0833,1);
	b.op(1); b.pI8(0);
	subject(0x04C5,100,true); subject(0x0833,1,true);
	b.op(0x0364,true); b.pI8(1); b.pI8(100); check();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	host.sight={{0,0,1},0,1,0,1,1,.1f,200};
	const float edge[]={4.5f,5,1}, farPoint[]={0,201,1};
	assert(host.sight.contains(edge,0) && !host.sight.contains(farPoint,0));
	assert(host.sight.contains(farPoint,1) && !host.sight.contains(edge,-1));
	auto rolled=host.sight;
	rolled.sr=1; rolled.cr=0;
	assert(!rolled.contains(edge,0));
	auto& o=host.objects.slots[0];
	o.used=o.visible=true; o.health=100; o.scale=1; o.pos[1]=8; o.rotate(0,0,0);
	assert(vm.startThread(0)>=0);
	vm.update(16,256);
	assert(host.photos==1 && host.masks==5);
	vm.entityRemoved(scm::Parent::Char,100);
	vm.entityRemoved(scm::Parent::Object,1);
	host.blocked=true;
	vm.takePhoto();
	vm.update(16,256);
	for (int i=4;i<offset;i+=4) assert(vm.globalInt(i)==1);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] camera frustum, sight flags, spotting, occlusion and recycled photo subjects");
}

static void testVehicleTuning() {
	struct TuningHost : scm::Host {
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo info;
			if (h==2) info.kind=scm::VehicleInfo::Bike;
			return info;
		}
		scm::CarMods npc{},player{};
		bool engine=true;
		int wakes=0;
		scm::CarMods* carMods(int h) override { return h==1 ? &npc : h==2 ? &player : nullptr; }
		bool isPlayerInCar(int h) override { return h==2; }
		bool isCarDead(int h) override { return !carMods(h); }
		void setCarEngineOn(int h,bool on) override { assert(h==2); engine=on; }
		void wakeCar(int h) override { assert(carMods(h)); ++wakes; }
	} host;
	Builder b;
	auto one=[&](int op,int h=1) { b.op(op); b.pI8(h); };
	auto toggle=[&](int op,int n,int h=1) { one(op,h); b.pI8(n); };
	auto wait=[&] { one(1,0); };
	auto check=[&](int h,int off) {
		one(0x0803,h);
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	auto wheels=[&] {
		one(0x07F5); b.pF32(-1); b.pF32(.25f); b.pF32(.5f); b.pF32(2);
	};
	toggle(0x07FF,1,2); check(2,36);
	check(1,0); wheels(); wait();
	toggle(0x07FF,1); wheels(); check(1,4);
	b.op(0x096B);
	one(0x0572); one(0x09E9); one(0x09E9,2);
	toggle(0x081D,1,2); toggle(0x07EE,1); toggle(0x0216,1);
	one(0x088B); b.pF32(2.5f);
	one(0x0A11); b.pI8(32); b.pI16(140);
	one(0x0A12); b.pGlobal(8); b.pGlobal(12);
	wait();
	one(0x09FE); check(1,16); one(0x0572,0);
	toggle(0x081D,0,2); toggle(0x07EE,0); toggle(0x0216,0);
	one(0x088B); b.pF32(1);
	one(0x0A11); b.pI8(-1); b.pI16(256);
	wait();
	b.op(0x096C); wait();
	toggle(0x07FF,0); check(1,20); check(99,24);
	one(0x0A12,99); b.pGlobal(28); b.pGlobal(32);
	one(0x0572); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	auto& car=host.npc;
	vm.update(16);
	assert(!vm.globalInt(36) && !host.player.hydraulics());
	assert(!vm.globalInt(0) && !car.lift[3] && !host.wakes);
	vm.update(16);
	assert(vm.globalInt(4)==1 && car.hydraulics() && car.fitted[9]==88);
	assert(!car.lift[0] && car.lift[1]==64 && car.lift[2]==128 && car.lift[3]==255);
	assert(vm.rules().taxiNitro && car.taxi(420) && car.taxi(438) && !car.taxi(400));
	assert(!host.player.boostTicks && car.boostTicks==60);
	assert(car.boost(true) && car.boostTicks==60 && car.boost(false) && car.boostTicks==59);
	assert(host.player.engineBroken && !host.engine && car.forceSkids && car.taxiLight);
	assert(car.dragDelta==384 && vm.globalInt(8)==32 && vm.globalInt(12)==140);
	vm.update(16);
	assert(vm.globalInt(16)==1 && !car.lift[3] && !vm.rules().taxiNitro);
	assert(!host.player.engineBroken && host.engine && !car.forceSkids && !car.taxiLight);
	assert(!car.dragDelta && car.colour3==32 && car.colour4==140);
	vm.update(16);
	assert(car.lift[3]==255 && !car.boost(false));
	vm.update(16);
	assert(!car.hydraulics() && !car.lift[3] && !vm.globalInt(20) && !vm.globalInt(24));
	assert(vm.globalInt(28)==-1 && vm.globalInt(32)==-1 && vm.rules().taxiNitro);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(!vm.rules().taxiNitro);
	puts("  [PASS] Hydraulics, taxi bonus, NPC nitro, engine, skids, drag and extra paint");
}

static void testRemainingStockCommands() {
	struct EffectsHost : scm::Host {
		int traces=0,triggered=0,area=0;
		scm::Inventory inventory{};
		int objectArea() const override { return area; }
		int weaponInSlot(int,int slot) override { return inventory.at(slot); }
		int getCharWeapon(int) override { return inventory.selected; }
		int getCharWeaponAmmo(int,int type) override { return inventory.ammo(type); }
		bool isCarDead(int h) override { return h!=2 && h!=3; }
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo v{};
			if (h==2) v.kind=scm::VehicleInfo::Heli;
			return v;
		}
		bool getCarPos(int h,float& x,float& y,float& z) override {
			assert(h==2); x=3; y=4; z=5; return true;
		}
		void scriptTrace(const float* a,const float* end,int damage,int source) override {
			if (source) {
				assert(source==2 && a[0]==3 && a[1]==4 && end[1]==44 && damage>0);
			} else {
				assert(a[0]==1 && end[2]==6 && damage==17);
			}
			++traces;
		}
		void triggerCharge(const scm::WorldEffects::Charge& c) override {
			assert(c.area==area && c.vehicle!=7);
			++triggered;
		}
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto line=[&](int op,float x) {
		b.op(op); b.pF32(x);
		for (int i=2;i<=6;++i) b.pF32(i);
		if (op==0x06BC) b.pI8(17);
	};
	b.op(0x0A4E); b.op(0x0A4E);
	b.op(0x09F8);
	line(0x058A,1); line(0x06BC,1); line(0x06BC,NAN);
	for (int i:{2,3,4}) { b.op(0x0541); b.pI8(i); }
	b.op(0x09D9); b.op(0x09D9); wait();
	b.op(0x09F8); line(0x058A,1); b.op(0x09D9); wait();
	b.op(0x06DF); b.pI8(1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	h.inventory.give(24,20); h.inventory.give(31,61);
	auto& fx=vm.effects;
	assert(fx.addCharge(1,2,3,-1,0) && fx.addCharge(1,2,3,7,0));
	assert(fx.addCharge(1,2,3,0,0) && fx.addCharge(1,2,3,-1,1));
	assert(!fx.addCharge(1,2,3,-1,0));
	fx.forgetVehicle(7);
	const int tid=vm.startThread(0);
	auto tick=[&]{ vm.update(16); assert(!vm.thread(tid)->faulted); };
	const bool enabled=particles::enabled;
	particles::enabled=false;
	tick();
	const auto& partner=vm.rules().coop.partner;
	assert(partner.ammo(24)==20 && partner.ammo(31)==61 && partner.selected==31);
	assert(h.traces==2 && h.triggered==2 && !fx.puffs[0].life && vm.stats().debugCounter==2);
	h.inventory.remove(24);
	assert(partner.has(24));
	h.area=1;
	particles::enabled=true;
	tick();
	assert(h.triggered==3 && !partner.has(24) && partner.ammo(31)==61);
	assert(fx.puffs[0].life && fx.puffs[1].sprite.x>1 && fx.puffs[0].area==1 && h.traces==2);
	tick();
	particles::enabled=enabled;
	assert(!partner.initialized && h.inventory.ammo(31)==61);
	assert(!vm.stats().unknownOpcodes && !vm.stats().stubbedOpcodes);
	printf("  [PASS] Script effects, vehicle cleanup, cooperative inventory and debug counter\n");
}

static void testFrenzyAndPopulation() {
	struct Population : scm::Host {
		scm::Inventory inv{};
		scm::Combat npc{};
		bool dead=false,frozen=false,dismissed=false;
		float height=0;
		int createChar(int type,int model,float x,float y,float z) override {
			assert(type==6 && model==285 && x==1 && y==2 && z==10);
			height=z; return 100;
		}
		bool doesCharExist(int h) override { return h==1 || h==100; }
		bool isCharDead(int h) override { return h==100 && dead; }
		void setCharPos(int h,float,float,float z) override { assert(h==100); height=z; }
		void freezeChar(int h,bool on) override { assert(h==100); frozen=on; }
		float getGroundZ(float,float,float) override { return 7; }
		void dismissCompanions() override { dismissed=true; }
		scm::Combat* actorCombat(int h) override { return h==100 ? &npc : nullptr; }
		int getCharWeapon(int) override { return inv.selected; }
		int getCharWeaponAmmo(int,int type) override { return inv.ammo(type); }
		int weaponInSlot(int,int slot) override { return inv.at(slot); }
		void setCharAmmo(int,int type,int n) override { inv.setAmmo(type,n); }
		void giveCharWeapon(int,int type,int n) override { inv.give(type,n); }
		void setCharWeapon(int,int type) override { inv.selected=type; }
		void removeCharWeapon(int,int type) override { inv.remove(type); }
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto status=[&]{ b.op(0x01FA); b.pGlobal(0); wait(); };
	auto start=[&](int ms,int model) {
		b.op(0x01F9); b.pShortStr("RAMPAGE"); b.pI8(22); b.pI16(ms); b.pI8(1);
		b.pI16(model); b.pI8(-1); b.pI8(-1); b.pI8(-1); b.pI8(0);
	};
	status();
	start(5000,42);
	b.op(0x0237); for (int i:{3,22,24,0}) b.pI8(i);
	b.op(0x098A); b.pF32(12);
	b.op(0x099F); b.pI8(100); b.pI8(1);
	b.op(0x0A3D); b.pI8(1);
	b.op(0x0503); b.pI8(6); b.pI16(285);
	b.pF32(1); b.pF32(2); b.pF32(10); b.pGlobal(4);
	status(); status();
	start(500,-1); status(); status();
	start(-1,-3); status();
	b.op(0x09C2); status();
	b.op(0x0A43); b.op(0x0A3D); b.pI8(0);
	b.op(0x099F); b.pI8(100); b.pI8(0);
	b.op(0x09A8); b.pI8(100); wait();
	b.op(0x09A8); b.pI8(100); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	h.inv.give(24,17);
	const int tid=vm.startThread(0);
	auto tick=[&](int ms=16) { vm.update(ms); assert(!vm.thread(tid)->faulted); return vm.globalInt(0); };
	assert(tick()==0 && tick()==1);
	assert(vm.globalInt(4)==100 && h.frozen && h.inv.selected==22);
	const auto& rules=vm.rules();
	assert(rules.gangGear[3].custom && rules.gangGear[3].types[1]==24 && !rules.gangGear[2].custom);
	assert(rules.riotHearing==12 && h.npc.ignoreRange && rules.passengerPayment(50)==10);
	vm.frenzyEvent(41,22); vm.frenzyEvent(42,24);
	assert(vm.frenzy.remaining==1);
	vm.frenzyEvent(42,22);
	assert(tick(500)==2 && h.frozen && h.height==8.5f && h.inv.selected==24 && h.inv.ammo(24)==17);
	assert(tick(500)==1 && !h.frozen && h.height==7);
	assert(tick(500)==3 && h.inv.selected==24);
	assert(tick()==1 && vm.frenzy.matches(481,true,true) && !vm.frenzy.matches(400,true,false));
	assert(tick(5000)==3 && h.inv.ammo(24)==17);
	tick();
	assert(h.dismissed && !h.npc.ignoreRange && rules.passengerPayment(50)==-10 && !vm.thread(tid)->condResult);
	h.dead=h.npc.headMissing=true;
	tick();
	assert(vm.thread(tid)->condResult && !vm.stats().unknownOpcodes && !vm.stats().stubbedOpcodes);
	printf("  [PASS] Rampage status, filters, inventory restoration, descent and population rules\n");
}

static void testAircraftAndBuildingCommands() {
	struct AirHost : scm::Host {
		scm::VehicleTargeting vehicle{};
		int flights=0;
		int buildingIndex(int model) override { return model==-7 ? 0 : model==-8 ? 1 : -1; }
		void attackPlayer(int h,int op,float value) override {
			assert(h==2);
			const int expected[]={0x070E,0x0724,0x08A2};
			assert(flights<3 && op==expected[flights] && value==10.f+flights);
			++flights;
		}
		void selectCarWeapon(int h,int selection) override {
			assert(h==2 && selection==1);
			vehicle.selection=selection;
		}
		void carPolicy(int h,int op,bool on) override {
			assert(h==2 && (op==0x084E || op==0x08F2));
			vehicle.set(op,on);
		}
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto single=[&](int op,int value){ b.op(op); b.pI8(value); };
	auto pair=[&](int op,int actor,int value){ single(op,actor); b.pI8(value); };
	auto check=[&](int model,bool neg=false){ pair(0x0A3A|(neg ? 0x8000 : 0),0,model); wait(); };
	for (int i=0;i<3;++i) {
		const int ops[]={0x070E,0x0724,0x08A2};
		pair(ops[i],2,0); b.pF32(10.f+i);
	}
	pair(0x070E,2,1); b.pF32(5);
	pair(0x0724,2,0); b.pF32(NAN);
	pair(0x0841,2,1); pair(0x0841,2,-1);
	pair(0x084E,2,1); pair(0x08F2,2,0);
	single(0x07A8,1); check(-9);
	pair(0x08F2,2,1);
	single(0x09E4,1); check(-7);
	pair(0x084E,2,0);
	single(0x07A8,0); check(-8,true);
	single(0x0A24,1); single(0x0A3B,1); check(-7);
	single(0x0A24,0); single(0x0A3B,0); check(-7);
	single(0x09E4,0); check(-8);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&](int ms=16) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(!tick() && h.flights==3 && h.vehicle.selection==1);
	assert(h.vehicle.eligible(false) && !h.vehicle.eligible(true));
	assert(!vm.sitePulse(-1500,300,30) && vm.sitePulse(100,1800,30));
	assert(!vm.sitePulse(100,1800,30));
	vm.buildingHit(0);
	assert(tick() && h.vehicle.eligible(true));
	assert(tick(2500) && !h.vehicle.eligible(true) && !h.vehicle.eligible(false));
	assert(!vm.sitePulse(100,1800,30) && vm.sitePulse(-1500,300,30));
	assert(tick() && !vm.rules().siteActive(-1500,300,30));
	assert(!tick() && vm.rules().siteActive(-1500,300,30));
	vm.buildingHit(1);
	assert(tick() && !vm.rules().siteActive(-1500,300,30));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Aircraft orders, vehicle targeting, zone switches and last building model\n");
}

static void testAreaAndVehicleCommands() {
	struct AreaHost : scm::Host {
		scm::Combat npc{};
		bool firing=true,freebies=false,handling=false,crash=false,chase=false;
		int boost=0;
		bool shooting(int h) override { return h==100 && firing; }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=1; y=-1; z=30;
			return h==100;
		}
		bool projectileIn(const scm::FireRegion& box) override { return box.contains(1,-1,2); }
		scm::Combat* actorCombat(int h) override { return h==100 ? &npc : nullptr; }
		void carPolicy(int h,int op,bool on) override {
			assert(h==2);
			if (op==0x08F3) freebies=on;
			else { assert(op==0x0A21); handling=on; }
		}
		void heliChase(int h,int actor,int car,float radius) override {
			assert(h==3 && actor==100 && car==-1 && radius==8);
			chase=true;
		}
		void heliControl(int h,int op,float value) override {
			assert(h==3);
			if (op==0x07BB) boost=int(value);
			else { assert(op==0x0564 && value==0); crash=true; }
		}
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto flags=[&](int on) {
		for (int op:{0x0433,0x08F3,0x0A21}) { b.op(op); b.pI8(op==0x0433 ? 100 : 2); b.pI8(on); }
		b.op(0x0A24); b.pI8(on);
	};
	auto shot=[&] {
		b.op(0x02D6); b.pI8(100);
		for (int i:{1,1,-1,-1}) b.pF32(i);
		b.pI8(0); wait();
	};
	auto box=[&](int op,float height) {
		b.op(op); b.pF32(1); b.pF32(1); b.pF32(height);
		for (int i:{-1,-1,0}) b.pF32(i);
	};
	flags(1);
	b.op(0x0727); b.pI8(3); b.pI8(100); b.pI8(-1); b.pF32(8);
	b.op(0x07BB); b.pI8(3); b.pI8(50);
	box(0x0830,1); shot();
	flags(0); b.op(0x0564); b.pI8(3); shot();
	box(0x02EE,2); wait();
	box(0x02EE,1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick() && h.npc.aggressive && h.freebies && h.handling && h.chase && h.boost==50);
	assert(!vm.rules().militaryZone(100,1800,20));
	const auto& table=vm.rules().table;
	float pos[]={.9f,0,.3f},dest[]={1.1f,0,.2f},vel[]={2,0,-1};
	assert(!table.roll(3003,1,pos,dest,vel,.1f) && !table.roll(3004,0,pos,dest,vel,.1f));
	assert(table.roll(3003,0,pos,dest,vel,.1f) && dest[0]==1 && vel[0]<0 && dest[2]==pos[2] && !vel[2]);
	h.firing=false;
	assert(!tick() && !h.npc.aggressive && !h.freebies && !h.handling && h.crash);
	assert(vm.rules().militaryZone(100,1800,20) && !vm.rules().militaryZone(100,1800,300));
	assert(tick());
	assert(!tick());
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] Area conditions, helicopter commands, actor and car flags, restricted zones and pool rails\n");
}

static void testWorldEffectsCommands() {
	struct EffectsHost : scm::Host {
		int blasts=0,sounds=0,money=0;
		void scriptExplosion(float,float,float,bool sound) override { ++blasts; sounds+=sound; }
		int firstPed(const scm::FireRegion& b,bool buyers) override {
			assert(b.contains(1,0,0) && !b.contains(3,0,0));
			assert(b.sphere==buyers && b.contains(1,1,1)!=buyers);
			return buyers ? 101 : 100;
		}
		int getMoney() override { return money; }
		void addMoney(int n) override { money+=n; }
	} h;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto origin=[&]{ for (int i=0;i<3;++i) b.pF32(0); };
	auto query=[&](int type) {
		b.op(0x0356); b.pI8(type);
		for (int i:{1,1,1,-1,-1,-1}) b.pF32(i);
		wait();
	};
	auto collision=[&](int state) {
		b.op(0x0985); origin(); b.pF32(2); b.pI16(1234); b.pI8(state); b.pI8(1);
	};
	auto burst=[&](int op) {
		b.op(op); origin(); b.pF32(4); b.pF32(0); b.pF32(1); b.pI8(2);
		if (op==0x0876) b.pI8(0);
	};
	b.op(0x0565); origin(); b.pI8(6); burst(0x08EB); query(6); query(5);
	b.op(0x020C); origin(); b.pI8(2);
	b.op(0x0948); origin(); b.pI8(3); b.pF32(2);
	burst(0x08EB); burst(0x0876);
	b.op(0x089E); origin(); b.pF32(1); b.pGlobal(0);
	b.op(0x0A3E); origin(); for (int i=0;i<3;++i) b.pF32(1); b.pGlobal(4);
	collision(0); query(-1);
	collision(1); query(3);
	collision(0); wait();
	const auto pizza=scm::Clothes::key("pizzalow");
	b.op(0x075E); b.pShortStr("FDpiza");
	for (int i=0;i<2;++i) {
		b.op(0x0790); b.pI32(pizza);
		if (i) b.op(0x087C);
		b.op(0x0942); b.pI32(pizza); wait();
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	auto& o=h.objects.slots[0];
	o.used=o.collision=true; o.model=1234;
	const int tid=vm.startThread(0);
	auto tick=[&](int ms=16) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	const bool previous=particles::enabled;
	particles::enabled=false;
	assert(tick() && h.blasts==1 && !h.sounds && !vm.effects.puffs[0].life);
	particles::enabled=true;
	assert(!tick());
	assert(tick() && h.blasts==3 && h.sounds==2 && vm.presentation().amplitude==2);
	assert(vm.globalInt(0)==101 && vm.globalInt(4)==100);
	assert(vm.effects.puffs[0].life && vm.effects.puffs[2].type==scm::WorldEffects::Puff::Bird);
	assert(o.collision && vm.rules().playerCombat.ignoredObject==1);
	assert(!tick(450) && !vm.rules().playerCombat.ignoredObject);
	assert(!vm.effects.puffs[0].life && vm.effects.puffs[2].sprite.x>0);
	tick();
	assert(vm.rules().playerCombat.ignoredObject==1);
	vm.entityRemoved(scm::Parent::Object,1);
	assert(!vm.rules().playerCombat.ignoredObject);
	assert(!tick());
	h.money=10;
	assert(tick() && h.money==8);
	particles::enabled=previous;
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] World bursts, explosion queries, nearby actors, collision exceptions and purchases\n");
}

static void testInventoryCommands() {
	struct InventoryHost : scm::Host {
		scm::Inventory player{},npc{};
		scm::Combat flags{};
		bool doesCharExist(int h) override { return h==1 || h==100; }
		scm::Combat* actorCombat(int h) override { return h==100 ? &flags : nullptr; }
		scm::Inventory& items(int h) { assert(doesCharExist(h)); return h==1 ? player : npc; }
		void giveCharWeapon(int h,int t,int n) override { items(h).give(t,n); }
		bool hasItem(int h,int t) override { return items(h).has(t); }
		int weaponInSlot(int h,int slot) override { return items(h).at(slot); }
		int getCharWeaponAmmo(int h,int t) override { return items(h).ammo(t); }
		void setCharAmmo(int h,int t,int n) override { items(h).setAmmo(t,n); }
		void removeCharWeapon(int h,int t) override { items(h).remove(t); }
	} host;
	Builder b;
	auto one=[&](int op,int h) { b.op(op); b.pI8(h); };
	auto two=[&](int op,int h,int n) { one(op,h); b.pI8(n); };
	auto change=[&](int op,int h,int t,int count) { two(op,h,t); b.pI32(count); };
	auto read=[&](int h,int slot,int off) {
		two(0x04B8,h,slot);
		for (int i=0;i<3;++i) b.pGlobal(off+i*4);
	};
	change(0x01B2,100,22,25);
	change(0x01B2,100,32,40);
	change(0x0114,100,22,5);
	change(0x017B,100,32,15);
	change(0x0114,100,24,99);
	read(100,2,4); read(100,4,16);
	read(100,-1,28); read(99,2,40);
	one(0x0781,46); b.pGlobal(52);
	one(0x0782,40); b.pGlobal(56);
	one(0x0781,99); b.pGlobal(60);
	one(0x0782,-1); b.pGlobal(64);
	two(0x0331,0,1); two(0x0563,0,45);
	two(0x087E,100,1); two(0x0A27,100,1);
	one(1,0);
	change(0x0114,100,22,INT32_MAX);
	change(0x017B,100,32,-10);
	two(0x0555,100,24);
	change(0x01B2,1,29,80);
	two(0x0563,0,20);
	two(0x0331,1,0);
	one(1,0);
	two(0x0555,100,32);
	two(0x0A27,100,0);
	one(1,0);
	one(0x048F,100); two(0x0331,0,0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick();
	assert(vm.globalInt(4)==22 && vm.globalInt(8)==30 && vm.globalInt(12)==346);
	assert(vm.globalInt(16)==32 && vm.globalInt(20)==15 && vm.globalInt(24)==372);
	for (int off : {28,40}) assert(!vm.globalInt(off) && !vm.globalInt(off+4) && vm.globalInt(off+8)==-1);
	assert(vm.globalInt(52)==371 && vm.globalInt(56)==12 && vm.globalInt(60)==-1 && vm.globalInt(64)==-1);
	assert(vm.rules().playerCombat.fastReload && host.player.ammo(28)==45);
	assert(host.flags.persistDrops && host.flags.dropWeapon && host.npc.selected==32);
	tick();
	assert(host.npc.ammo(22)==65535 && host.npc.ammo(32)==0);
	assert(host.player.ammo(29)==20 && !host.player.has(28) && vm.rules().playerCombat.fastReload);
	tick();
	assert(!host.npc.selected && !host.npc.has(32) && host.npc.has(22));
	assert(!host.flags.persistDrops && host.flags.dropWeapon);
	tick();
	assert(!host.npc.has(22) && host.player.has(29) && !vm.rules().playerCombat.fastReload);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	auto& pool=host.pickups;
	const int drop=pool.deathDrop(372,15,1,2,3,0);
	assert(drop && pool.get(drop)->live());
	const auto& e=pool.extra[drop-1-scm::Pickups::Stock];
	assert(e.deathDrop && e.amount==15 && scm::Inventory::fromModel(e.model)==32);
	pool.get(drop)->removed=true;
	assert(pool.create(scm::Pickups::Cash,0,0,0,0,1)==drop && !e.deathDrop);
	puts("  [PASS] inventory slots, counts, removal, flags and pickup reuse");
}

static void testSwimDepth() {
	struct Swimmer : scm::Host {
		float x=0,z=-1.1f;
		scm::Combat stats{};
		bool wet=true,loading=true;
		int strokes=0;
		bool doesCharExist(int h) override { return h==100; }
		bool isCharDead(int h) override { return h!=100; }
		scm::Combat* actorCombat(int) override { return &stats; }
		bool charInWater(int) override { return wet; }
		bool swimSurface(float,float,float& level) override { level=0; return wet; }
		bool getCharPos(int,float& a,float& b,float& c) override { a=x; b=0; c=z; return true; }
		void setCharPos(int,float a,float,float c) override { x=a; z=c; }
		bool deferAnimation(int,const scm::Animation&) override { return loading; }
		void playAnimation(int,const scm::Animation& a) override {
			assert(a.task==0x07E1 && !strcmp(a.block,"swim"));
			++strokes;
		}
	} h;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto query=[&](int off) { b.op(0x0966); b.pI8(100); b.pGlobal(off); wait(); };
	auto speed=[&](float v) { b.op(0x0A28); b.pI8(100); b.pF32(v); };
	auto swim=[&](float x,float z) {
		b.op(0x07E1); b.pI8(100); b.pF32(x); b.pF32(0); b.pF32(z); wait();
	};
	swim(1,-3.1f);
	query(0);
	speed(0); query(4);
	speed(2); wait();
	query(8);
	wait();
	swim(5,4);
	query(12);
	wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const auto id=vm.startThread(0);
	auto step=[&](int ms) { vm.update(ms); assert(!vm.thread(id)->faulted); };
	step(16);
	step(300);
	assert(vm.globalInt(0)==3 && !h.strokes && fabsf(h.z+1.7f)<.001f);
	h.loading=false;
	step(100);
	assert(vm.globalInt(4)==0 && h.strokes && fabsf(h.z+1.9f)<.001f);
	step(250);
	assert(fabsf(h.z+1.9f)<.001f);
	step(100);
	assert(vm.globalInt(8)==4 && h.x==1 && fabsf(h.z+2.3f)<.001f);
	step(250);
	assert(vm.scriptedSwim(100)<0 && fabsf(h.z+3.1f)<.001f);
	step(16);
	step(100);
	assert(vm.globalInt(12)==5 && fabsf(h.z+2.7f)<.001f);
	h.wet=false;
	step(200);
	assert(vm.scriptedSwim(100)<0 && fabsf(h.x-1.4f)<.001f);
	puts("  [PASS] swimming depth, pause, animation streaming, ascent and shoreline");
}

static void testSinglePlayerCommands() {
	struct PlayerHost : scm::Host {
		int removed=0,created=0;
		float x=0,rate=-1;
		scm::Combat swim{};
		void removePlayer() override { ++removed; }
		void setPlayerPos(float a,float b,float c) override { assert(a==2 && b==3 && c==4); ++created; }
		bool modelInArchive(int m) override { return m==105; }
		bool doesCharExist(int h) override { return h==1 || h==100; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		scm::Combat* actorCombat(int h) override { return h==100 ? &swim : nullptr; }
		bool charInWater(int h) override { return h==100; }
		bool swimSurface(float,float,float& z) override { z=1.1f; return true; }
		bool getCharPos(int h,float& a,float& b,float& c) override {
			a=x; b=c=0; return h==100;
		}
		void setCharPos(int h,float a,float,float) override { assert(h==100); x=a; }
		float animationCommand(int actor,int op,const char* name,float value) override {
			if (actor==100 && op==0x0393) { assert(!strcmp(name,value>1.5f ? "SWIM_crawl" : "Swim_Breast")); rate=value; }
			return 0;
		}
	} host;
	Builder b;
	auto one=[&](int op,int h) { b.op(op); b.pI8(h); };
	auto wait=[&] { one(1,0); };
	auto create=[&](int id,int offset) {
		one(0x0053,id); b.pF32(2); b.pF32(3); b.pF32(4); b.pGlobal(offset);
	};
	auto speed=[&](int h,float value) { one(0x0A28,h); b.pF32(value); };
	for (int op : {0x06E0,0x06F3,0x06FA,0x0A3F}) one(op,1);
	b.op(0x06F1); b.pF32(25);
	create(1,4);
	one(0x09C7,0); b.pI8(105);
	one(0x09C7,0); b.pI8(77);
	one(0x0665,1); b.pGlobal(8);
	one(0x08B1,1); one(0x09EB,1); b.pI8(0);
	speed(1,1.5f); speed(100,2);
	one(0x07E1,100); b.pF32(5); b.pF32(0); b.pF32(0);
	one(0x0256,1); wait();
	b.op(0x06F2);
	one(0x09EB,0); b.pI8(1);
	speed(100,.5f);
	one(0x0256,0); wait();
	one(0x06DF,1);
	one(0x08B2,1); one(0x09EB,0); b.pI8(0);
	one(0x01F5,0); b.pGlobal(12); wait();
	one(0x06DF,0); one(0x06DF,0);
	one(0x01F5,0); b.pGlobal(16);
	one(0x056D,1); wait();
	create(0,20);
	b.op(0x01F5); b.pGlobal(20); b.pGlobal(24);
	one(0x0256,0); wait();
	one(0x06E0,1); one(0x0A3F,1); b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&] { vm.update(100); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	const auto& r=vm.rules();
	assert(!tick());
	assert(r.coop.script && r.coop.camera && r.coop.targeting && r.coop.separateCars && r.coop.distance==25);
	assert(!host.created && vm.globalInt(4)==-1 && vm.globalInt(8)==105);
	assert(r.presentation.vision==scm::Presentation::Night && r.playerCombat.swimScale()==384 && host.rate==2);
	assert(tick());
	assert(r.coop.distance==-1 && r.presentation.vision==scm::Presentation::Normal);
	assert(fabsf(host.x-.4f)<.001f && host.rate==.5f);
	tick();
	assert(!host.removed && vm.globalInt(12)==1 && !r.coop.camera && !r.coop.script);
	assert(fabsf(host.x-.5f)<.001f && r.presentation.vision==scm::Presentation::Normal);
	assert(!tick());
	assert(host.removed==1 && r.playerRemoved && !r.playerModel && vm.globalInt(16)==-1);
	assert(tick());
	assert(host.created==1 && !r.playerRemoved && vm.globalInt(20)==0 && vm.globalInt(24)==1);
	tick();
	assert(!r.coop.camera && !r.coop.script && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] player lifecycle, co-op isolation, model, goggles and live swim speed\n");
}

static void testSystemCommands() {
	struct SystemHost : scm::Host {
		int trace=0, shakes=0;
		void readClock(scm::ClockSnapshot& c) override { c.day=31; c.month=12; }
		void debugStep(const char*,uint32_t ip,uint16_t op) override {
			assert(ip==2 && op==0x0835); ++trace;
		}
		void mouseDelta(float& x,float& y) override { x=-4; y=7; }
		bool mouseInverted() override { return true; }
		void shakePad(int ms,int strength) override { assert(ms==350 && strength==255); ++shakes; }
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	b.op(0x00C3);
	b.op(0x0835); b.pGlobal(4); b.pGlobal(8);
	b.op(0x00C4);
	b.op(0x09A9); b.pShortStr("gAnToN"); b.pGlobal(12);
	b.op(0x09A9); b.u8(scm::PARAM_PASCAL_STR); b.u8(255);
	for (int i=0;i<255;++i) b.u8('X');
	b.pGlobal(16);
	b.op(0x0A4A); b.pGlobal(20); b.pGlobal(24);
	for (int pad : {1,0}) { b.op(0x015B); b.pI8(pad); b.pI16(350); b.pI16(300); }
	b.op(0x057E); b.pI8(1);
	b.op(0x0A4C); wait();
	b.op(0x0445); wait();
	b.op(0x057E); b.pI8(0);
	b.op(0x0460); b.pF32(50); b.pI16(200);
	b.op(0x0160); b.pF32(12); b.pF32(0); b.pF32(0); b.pI8(1);
	b.op(0x0445); wait();
	wait(); wait();
	b.op(0x015A); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&](int ms) { vm.update(ms); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick(16));
	assert(vm.globalInt(4)==31 && vm.globalInt(8)==12 && host.shakes==1);
	assert(uint32_t(vm.globalInt(12))==0xcf08834e && uint32_t(vm.globalInt(16))==0x912b399a);
	assert(vm.globalFloat(20)==-4 && vm.globalFloat(24)==7);
	assert(vm.rules().stadium && !vm.thread(tid)->debugEnabled && host.trace==1);
	assert(!tick(16));
	vm.recordVehicleCheat();
	assert(tick(16));
	assert(!vm.rules().stadium && vm.camera().remaining==200);
	auto aim=[&] { scm::CameraView view{}; vm.camera().apply(view); return view.target[0]; };
	assert(aim()==0);
	tick(100); assert(fabsf(aim()-8)<.001f);
	tick(100); assert(aim()==12);
	tick(16); assert(vm.camera().remaining==scm::ScriptCamera::ReturnMs);
	tick(16);
	assert(host.trace==1 && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	Builder check;
	check.op(0x0445); check.op(1); check.pI8(0);
	assert(vm.openBuffer(check.buf.data(),check.pos(),1024,false));
	const int fresh=vm.startThread(0);
	assert(fresh>=0);
	vm.update(16);
	assert(!vm.thread(fresh)->condResult && !vm.thread(fresh)->faulted);
	printf("  [PASS] debug trace, clock, hashes, input, cheats, stadium and camera blending\n");
}

static void testPlacementCommands() {
	struct WorldHost : scm::Host {
		int swaps=0,casts=0;
		bool clearSight(const float* a,const float* b,int mask) override {
			assert(mask==scm::Sight::Buildings && a[2]>5.5f && b[2]<6.5f);
			++casts;
			return true;
		}
		bool editBuilding(float x,float y,float z,float radius,int from,int value,bool swap) override {
			assert(x==4 && y==5 && z==6 && from==-7);
			if (swap) { assert(value==-8 && radius==10); ++swaps; }
			else assert(radius==0);
			return swap;
		}
		bool worldOccupied(const scm::AreaBox& b,int mask) override {
			if (mask==scm::Sight::Cars) {
				assert(b.lo[0]==3 && b.hi[1]==6 && b.lo[2]==5);
				return true;
			}
			return false;
		}
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto edit=[&](int op,int value) {
		b.op(op); b.pF32(4); b.pF32(5); b.pF32(6); b.pF32(10); b.pI8(-7); b.pI8(value);
	};
	auto occupied=[&](int mask) {
		b.op(0x0339);
		for (int n : {5,6,7,3,4,5}) b.pF32(n);
		for (int i=0;i<5;++i) b.pI8((mask>>i)&1);
		wait();
	};
	b.op(0x03B7); b.pI8(0);
	b.op(0x0A19); b.pShortStr("GANTON");
	b.op(0x07DF); b.pF32(6); b.pF32(6); b.pF32(0); b.pF32(0);
	b.op(0x01BC); b.pI8(1); b.pF32(4); b.pF32(5); b.pF32(6);
	b.op(0x080A); b.pI8(1); b.pI8(0); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	edit(0x03B6,-8);
	b.op(0x0905); b.pI8(1); b.pI8(1);
	b.op(0x0392); b.pI8(1); b.pI8(1);
	b.op(0x095B); b.pI8(1); wait();
	b.op(0x09FC); b.pI8(1); wait();
	b.op(0x09FC); b.pI8(1); wait();
	edit(0x088D,0);
	occupied(scm::Sight::Objects);
	edit(0x088D,1);
	occupied(scm::Sight::Objects);
	occupied(scm::Sight::Cars);
	occupied(scm::Sight::Particles);
	b.op(0x0905); b.pI8(1); b.pI8(0);
	b.op(0x03B7); b.pI8(1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(-7,1,2,3)==1);
	char oil[]="OIL_PUDDLE", smoke[]="smoke";
	const int inside=vm.effects.create(oil,4,5,6,0,false);
	const int outside=vm.effects.create(oil,9,5,6,0,false);
	const int other=vm.effects.create(smoke,4,5,6,0,false);
	assert(inside && outside && other);
	vm.effects.find(other,false)->playing=true;
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick());
	assert(!vm.effects.find(inside,false) && vm.effects.find(outside,false) && vm.effects.find(other,false));
	assert(host.swaps==1 && !vm.rules().processWorld && host.objects.get(1)->locked);
	assert(!strcmp(vm.visibility().areaKey,"GANTON") && vm.visibility().areaMs);
	for (int i=1;i<=3;++i) assert(vm.globalFloat(i*4)==i);
	assert(!tick() && host.casts==3);
	assert(host.createObject(-9,4,5,6)==2);
	assert(tick());
	host.deleteObject(2);
	assert(!tick() && !host.objects.get(1)->collision);
	assert(tick() && host.objects.get(1)->collision);
	assert(tick());
	assert(tick());
	tick();
	assert(vm.rules().processWorld && !host.objects.get(1)->locked);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] world edits, area masks, oil removal, door and object state\n");
}

static void testActorCommands() {
	struct ActorHost : scm::Host {
		scm::Combat flags{};
		int armour=30,hp=100;
		bool chasing=false;
		scm::Combat* actorCombat(int h) override { return h==100 ? &flags : nullptr; }
		bool isCharDead(int h) override { return h!=100 || hp==0; }
		int charArmour(int h) override { return h==100 ? armour : 0; }
		void addArmour(int h,int n) override { assert(h==100); armour+=n; }
		int getCharHealth(int h) override { assert(h==100); return hp; }
		void setCharHealth(int h,int n) override { assert(h==100); hp=n; }
		void taskApproach(int h,int op,int target,int ms,float radius) override {
			assert(h==100 && op==0x06E4 && target==1 && ms==-1 && radius>0);
			chasing=true;
		}
	} host;
	Builder b;
	auto actor=[&](int op) { b.op(op); b.pI8(100); };
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto damage=[&](int n,bool use) { actor(0x0851); b.pI8(n); b.pI8(use); };
	auto flags=[&](int state) {
		for (int op : {0x0770,0x093B,0x0982,0x09A7,0x09B6}) { actor(op); b.pI8(state); }
	};
	actor(0x04DD); b.pGlobal(4);
	damage(20,true);
	actor(0x04DD); b.pGlobal(8);
	damage(15,false);
	b.op(0x04E3); b.pI8(0); b.pI8(2); b.pI8(32);
	actor(0x074E); b.pF32(12.5f); b.pI8(3);
	flags(1);
	actor(0x06E4); b.pI8(1);
	wait();
	flags(0);
	damage(-10,true);
	damage(25,true);
	wait();
	damage(100,true);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	vm.update(16);
	const auto& c=host.flags;
	assert(vm.globalInt(4)==30 && vm.globalInt(8)==10 && host.hp==85 && host.armour==10);
	assert(host.chasing && vm.rules().playerMood==2);
	assert(c.informCustom && c.informRadius==12.5f && c.informCount==3);
	assert(c.priority && c.vest && !c.upperOnly && c.dieInCar && c.drugged && c.wanted);
	assert(c.sway(0)<0 && c.sway(64)>0);
	vm.update(16);
	assert(!c.priority && !c.vest && !c.dieInCar && !c.drugged && !c.wanted && c.sway(0)==0);
	assert(host.hp==70 && !host.armour && vm.rules().moodMs==16);
	vm.update(16);
	assert(!host.hp && !vm.rules().playerMood);
	assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] actor armour, damage, mood expiry, arrest and NPC policies\n");
}

static void testDeckAndCheckpointCommands() {
	struct TestHost : scm::Host {
		int language() override { return 2; }
		int objectArea() const override { return 7; }
		bool moved=false,turned=false;
		void moveCheckpoint(int h,float x,float y,float z) override {
			assert(h==3 && x==1 && y==-2 && z==4); moved=true;
		}
		void setCheckpointHeading(int h,float a) override {
			assert(h==3 && a==90); turned=true;
		}
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	b.op(0x07F3); b.pI8(3); b.pF32(1); b.pF32(-2); b.pF32(4);
	b.op(0x0996); b.pI8(3); b.pF32(90);
	b.op(0x059D); b.pI8(2);
	for (int i=1;i<=105;++i) { b.op(0x059E); b.pGlobal(i*4); }
	wait();
	b.op(0x059D); b.pI8(1);
	for (int i=1;i<=52;++i) { b.op(0x059E); b.pGlobal(i*4); }
	wait();
	b.op(7); b.pLocal(0); b.pF32(1.5f);
	b.op(5); b.pGlobal(4); b.pF32(1.5f);
	b.op(0x07D7); b.pLocal(0); b.pGlobal(4); wait();
	b.op(0x0867); b.pI8(7); wait();
	b.op(0x0867); b.pI8(0); wait();
	b.op(0x040C); wait();
	for (int op : {0x0485,0x0A49,0x059A,0x0A4D}) { b.op(op,true); wait(); }
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	for (int decks : {2,1}) {
		tick();
		int counts[52]{};
		for (int i=1;i<=52*decks;++i) {
			const int n=vm.globalInt(i*4);
			assert(n>=1 && n<=52);
			++counts[n-1];
		}
		for (int n:counts) assert(n==decks);
		if (decks==2) assert(vm.globalInt(420)>=1 && vm.globalInt(420)<=52);
	}
	assert(host.moved && host.turned);
	assert(tick());
	assert(tick());
	assert(!tick());
	assert(tick()); // 040C
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__OpenBSD__) || defined(_WIN32) || defined(__APPLE__) || defined(__FreeBSD__)
	assert(!tick()); // NOT IS_PC_VERSION
#else
	assert(tick());
#endif
	for (int i=0;i<3;++i) assert(tick());
	tick();
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] card multiplicity, refill, checkpoint updates and platform conditions\n");
}

static void testWorldTrafficCommands() {
	struct TrafficHost : scm::Host {
		bool seated=false,avoid=false,ignore=false;
		int dirt=-1;
		void carPolicy(int h,int op,bool state) override {
			assert(h==7);
			if (op==0x0428) avoid=state;
			else { assert(op==0x09B0); ignore=!state; }
		}
		void carDirt(int h,uint8_t n) override { assert(h==7); dirt=n; }
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo v{}; v.model=h==7 ? 562 : -1; return v;
		}
		uint8_t vehicleType(int m) override { return m==562 ? vehdata::VEH_CAR : vehdata::VEH_UNKNOWN; }
		bool straightRoad(float x,float y,float z,float lo,float hi,float* out) override {
			assert(x==1 && y==2 && z==3 && lo==4 && hi==10);
			for (int i=0;i<7;++i) out[i]=i+1;
			return true;
		}
		bool spawnEmergency(int m,float x,float y,float z) override {
			assert(m==416 && x==1 && y==2 && z==3); return true;
		}
		void getPlayerPos(float& x,float& y,float& z) override { x=1; y=2; z=3; }
		bool isPlayerInAnyCar() override { return seated; }
		bool underCar(float x,float y,float z) override { return x==1 && y==2 && z==3; }
	} host;
	Builder b;
	auto xyz=[&] { b.pF32(1); b.pF32(2); b.pF32(3); };
	auto wait=[&] { b.op(1); b.pI8(0); };
	b.op(0x0428); b.pI8(7); b.pI8(1);
	b.op(0x09B0); b.pI8(7); b.pI8(0);
	b.op(0x0878); b.pI8(7); b.pF32(18);
	b.op(0x06EC); b.pI8(7); b.pGlobal(40);
	b.op(0x06EC); b.pI8(0); b.pGlobal(44);
	b.op(0x09BF); b.pI16(562);
	b.op(0x084D); b.pI8(1);
	b.op(0x0994); xyz();
	b.op(0x095D); b.pI8(1); wait();
	b.op(0x0995);
	b.op(0x0878); b.pI8(7); b.pF32(-1);
	b.op(0x095D); b.pI8(1); wait();
	for (int model : {416,400}) { b.op(0x085A); b.pI16(model); xyz(); wait(); }
	for (int hi : {10,2}) {
		b.op(0x04B9); xyz(); b.pF32(4); b.pF32(hi);
		for (int i=1;i<=7;++i) b.pGlobal(4*i);
		wait();
	}
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick());
	assert(host.avoid && host.ignore && host.dirt==15);
	assert(vm.globalInt(40)==3 && vm.globalInt(44)==0);
	assert(vm.rules().traffic.forcedModel==562 && vm.rules().interiorPeds && vm.wanderMarks.count==1);
	host.seated=true;
	assert(!tick());
	assert(!vm.wanderMarks.count && host.dirt==0);
	assert(tick());
	assert(!tick());
	assert(tick());
	for (int i=1;i<=7;++i) assert(vm.globalFloat(4*i)==i);
	assert(!tick());
	for (int i=1;i<=7;++i) assert(vm.globalFloat(4*i)==0);
	tick();
	assert(vm.rules().traffic.forcedModel==-1 && !vm.rules().interiorPeds);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	printf("  [PASS] world traffic commands, road outputs and mission cleanup\n");
}

static void testTrafficAndUpgrades() {
	struct TrafficHost : scm::Host {
		int calls=0;
		bool resident=false;
		bool right=false;
		bool upgradeReady(int part) override {
			return (resident && part==10) || part==37 || (part==41 && right);
		}
		scm::CarMods mods{};
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo info;
			if (h==3) info.model=585;
			if (h==1) info.model=411;
			return info;
		}
		scm::CarMods* carMods(int h) override { return h==1 ? &mods : nullptr; }
		void carMission(int actor,int car,int target,int mission,float speed,int style) override {
			assert(car==1);
			if (actor) {
				assert(actor==103 && target==2 && mission==31 && speed==6 && style==1);
				calls|=1;
			} else { assert(mission==11 && style==-1); calls|=2; }
		}
		void convoy(int car,bool enabled) override { assert(car==1 && enabled); calls|=4; }
		void stayOnBike(int actor,bool on) override { assert(actor==106 && on); calls|=8; }
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto pair=[&](int op,int a,int n) { b.op(op); b.pI8(a); b.pI16(n); };
	auto one=[&](int op,int n) { b.op(op); b.pI16(n); };
	pair(0x06E1,103,1); b.pI8(2); b.pI8(31); b.pF32(6); b.pI8(1);
	pair(0x00AF,1,11); pair(0x04BD,1,1);
	pair(0x08C6,106,3); pair(0x08C6,1,1); one(0x072C,0);
	b.op(0x04C0);
	for (int n=1; n<=6; ++n) b.pF32(n);
	b.pI8(1);
	pair(0x06E5,3,8); b.pGlobal(36);
	pair(0x06E5,1,8); b.pGlobal(0);
	pair(0x06E5,1,2); b.pGlobal(4);
	one(0x06E6,1009); b.pGlobal(8);
	one(0x06E6,999); b.pGlobal(12);
	one(0x06E9,1009); one(0x06EA,1009); wait();
	one(0x06EA,1009); wait();
	pair(0x06E7,1,1009); b.pGlobal(16);
	pair(0x06E7,1,1000); b.pGlobal(20);
	pair(0x06E7,2,1009); b.pGlobal(24);
	b.op(0x096B);
	pair(0x06E7,1,1010); b.pGlobal(28);
	pair(0x06E8,1,1009);
	one(0x06EB,1009); one(0x06EA,1009); wait();
	b.op(0x096C); b.op(0x04C1); one(0x072C,1); pair(0x08C6,1,0);
	one(0x06E9,1194); one(0x06EA,1194); wait();
	pair(0x06E8,1,1009); wait();
	one(0x06E9,1036); one(0x06EA,1036); wait();
	one(0x06EA,1036); wait();
	pair(0x06E8,1,1040); one(0x06EB,1036); one(0x06EA,1036); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(!tick() && host.calls==15);
	host.resident=true;
	assert(tick());
	const auto& r=vm.rules();
	assert(r.stayOnBike && !r.copsOnBikes && r.roadblocks.count==1);
	assert(r.roadblocks.lines[0].x==2.5f && r.roadblocks.lines[0].dy==3);
	const auto generation=r.roadblocks.generation;
	assert(vm.globalInt(36)==1008);
	assert(vm.globalInt(0)==1009 && vm.globalInt(4)==-1 && vm.globalInt(8)==8 && vm.globalInt(12)==-1);
	assert(!tick() && host.mods.fitted[8]==11 && host.mods.boostTicks==600);
	assert(vm.globalInt(16)>0 && vm.globalInt(20)==-1 && vm.globalInt(24)==-1);
	assert(!tick() && host.mods.fitted[8]==10 && host.mods.boostTicks==120);
	assert(!r.stayOnBike && r.copsOnBikes && !r.roadblocks.count && r.roadblocks.generation!=generation);
	tick();
	assert(!host.mods.fitted[8] && !host.mods.boostTicks);
	assert(!tick());
	host.right=true;
	assert(tick());
	host.mods.fitted[3]=37;
	assert(!tick() && !host.mods.fitted[3]);
	// Use the actual model name table without writing to the game file.
	const char* path="game/data/script/main.scm";
	if (!vm.openFile(path)) return;
	const auto start=vm.header().mainEntry;
	std::vector<uint8_t> data(vm.header().fileSize);
	FILE* file=fopen(path,"rb");
	assert(file && fread(data.data(),1,data.size(),file)==data.size());
	fclose(file);
	b.buf.clear();
	one(0x06E9,-229); pair(0x06E7,1,-229); b.pGlobal(32); one(0x06EA,1009); wait();
	assert(start+b.pos()<=data.size());
	memcpy(data.data()+start,b.buf.data(),b.pos());
	assert(vm.openBuffer(data.data(),data.size(),0,true));
	tid=vm.startThread(start);
	assert(tick() && vm.globalInt(32)>0 && host.mods.fitted[8]==10);
	vm.shutdown();
}

static void testPathRequestsAndVehicles() {
	struct Host : scm::Host {
		int calls=0;
		bool missionObstruction(const float* p,const float* r) override {
			return p[2]==3 && r[0]==1 && r[2]==3;
		}
		void heliGoto(int h,float x,float y,float z,float low,float high) override {
			assert(h==7 && x==1 && y==2 && z==3 && low==4 && high==5);
			calls|=1;
		}
		void heliFollow(int h,int actor,int car,float r) override {
			assert(h==7 && actor==-1 && car==2 && r==8);
			calls|=2;
		}
		void landingGear(int h,bool up) override { assert(h==3 && up); calls|=4; }
		int carriage(int h,int n) override { assert(h==6 && n==2); return 8; }
	} host;
	Builder b;
	auto xyz=[&] { b.pF32(1); b.pF32(2); b.pF32(3); };
	auto rect=[&](int op,float x,float y,float xx,float yy) {
		b.op(op); b.pF32(x); b.pF32(y); b.pF32(xx); b.pF32(yy);
	};
	auto wait=[&] { b.op(1); b.pI8(0); };
	b.op(0x03AF); b.pI8(0);
	b.op(0x0923); b.pI8(0);
	rect(0x0606,15,22,5,20);
	b.op(0x0500); b.pI8(0); b.pI8(0); b.pShortStr("VEST");
	wait();
	rect(0x0606,-5,-20,-2,-10);
	wait();
	b.op(0x0607);
	b.op(0x03AF); b.pI8(1);
	b.op(0x0923); b.pI8(1);
	b.op(0x0293); b.pGlobal(0);
	b.op(0x078A); b.pI8(6); b.pI8(2); b.pGlobal(4);
	b.op(0x07E4); b.pI16(517);
	for (int i=0; i<6; ++i) b.pGlobal(8+i*4);
	rect(0x0703,4000,4000,-4000,-4000); b.pI8(100);
	rect(0x0703,2046,-1636,2047,-1635); b.pI8(0);
	rect(0x0702,-4000,-4000,4000,4000); b.pGlobal(32);
	b.op(0x0506); b.pI16(517); b.pI8(1); b.pI8(3);
	b.op(0x0771); b.pI16(517); b.pI8(2);
	b.op(0x0674); b.pI16(517); b.pShortStr("LONG");
	b.op(0x0674); b.pI16(517); b.pShortStr("DS");
	b.op(0x04A2); b.pI8(7); xyz(); b.pF32(4); b.pF32(5);
	b.op(0x0726); b.pI8(7); b.pI8(-1); b.pI8(2); b.pF32(8);
	b.op(0x08E6); b.pI8(3); b.pI8(1);
	b.op(0x038A); xyz(); b.pF32(-1); b.pF32(-2); b.pF32(-3);
	wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	const auto& rules=vm.rules();
	tick();
	assert(vm.thread(tid)->condResult && !rules.streaming && !rules.ambientPlanes);
	assert(rules.pathRequest.contains(5,22) && rules.pathRequest.contains(15,20));
	assert(!rules.pathRequest.contains(10,19) && !rules.pathRequest.contains(16,21));
	tick();
	assert(!rules.pathRequest.contains(5,22) && rules.pathRequest.contains(-3,-11));
	tick();
	assert(!rules.pathRequest.active && rules.streaming && rules.ambientPlanes);
	assert(vm.thread(tid)->condResult && host.calls==7);
	assert(vm.globalInt(0)==0 && vm.globalInt(4)==8 && vm.globalInt(32)==99);
	assert(vm.globalFloat(12)<-3 && vm.globalFloat(24)>3);
	assert(vm.extras().take(517)==0x8A && !vm.extras().take(517));
}

static void testTrainPathsAndDisplay() {
	struct DisplayHost : scm::Host {
		int calls=0;
		bool nearestPedNode(float& x,float& y,float& z) override {
			if (x<0) return false;
			assert(x==1 && y==2 && z==3);
			x=11; y=22; z=33; return true;
		}
		void appropriateWeather() override { calls |= 1; }
		int createTrain(int type,float x,float y,float z,bool direction) override {
			assert(type==13 && x==1 && y==2 && z==3 && !direction);
			calls |= 2; return 7;
		}
		void trainSpeed(int h,float speed,bool cruise) override {
			assert(h==7 && speed==(cruise ? 8.f : 5.f));
			calls |= cruise ? 4 : 8;
		}
		int stringWidth(const char* key,const scm::TextStyle& style) override {
			assert(!strcmp(key,"TITLE") && style.width==1);
			calls |= 16; return 73;
		}
	} host;
	Builder b;
	auto xyz=[&] { b.pF32(1); b.pF32(2); b.pF32(3); };
	auto one=[&](int op,int n) { b.op(op); b.pI8(n); };
	auto window=[&](int layer) {
		b.op(0x0937); xyz(); b.pF32(4); b.pShortStr("HEAD"); b.pI8(layer);
	};
	one(0x0912,1); b.pI16(355); b.pI16(370);
	one(0x0A2D,1); b.op(0x0989); b.pI16(200);
	window(3); window(1);
	b.op(0x09FD); b.pShortStr("TITLE"); b.pGlobal(0);
	b.op(0x041D); b.pF32(.2f); one(0x0924,1); b.pI8(-1);
	one(0x0A2F,1); one(0x09AD,2); b.op(0x0915);
	b.op(0x02C0); xyz(); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	for (int i=0; i<2; ++i) { b.op(0x0994); xyz(); }
	one(0x06D8,13); xyz(); b.pI8(0); b.pGlobal(16);
	b.op(0x06DC); b.pGlobal(16); b.pF32(5);
	b.op(0x06DD); b.pGlobal(16); b.pF32(8);
	one(1,0);
	b.op(0x02C0); b.pF32(-1); b.pF32(2); b.pF32(3);
	b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	one(0x0924,0); b.pI8(-1);
	b.op(0x041D); b.pF32(-1);
	one(1,0); b.op(0x00D8); one(1,0); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick();
	assert(vm.thread(tid)->condResult);
	assert(host.calls==31 && vm.globalInt(0)==73 && vm.globalInt(16)==7);
	assert(vm.globalFloat(4)==11 && vm.globalFloat(8)==22 && vm.globalFloat(12)==33);
	const auto& hud=vm.missionHud();
	assert(hud.customPosition && hud.margin==355 && hud.messageWidth==370 && hud.helpWidth==200 && hud.titleBeforeFade);
	const auto& text=vm.textCommands();
	assert(text.windowCount==2 && text.windows[0].layer==1 && !strcmp(text.windows[1].key,"HEAD"));
	const auto& rules=vm.rules();
	assert(rules.nearClip==.2f && rules.photoView && rules.darkness==22 && rules.carCamera==2);
	auto& marks=vm.wanderMarks;
	assert(marks.count==1);
	auto lookup=[](float x,float y,float z) { assert(x==1 && y==2 && z==3); return 42; };
	marks.resolve(300,300,lookup); assert(!marks.blocked(42));
	marks.resolve(1,1,lookup); assert(marks.blocked(42));
	marks.add(NAN,0,0);
	marks.add(2.f,1.f,3.f);
	marks.resolve(1,1,[](float,float,float) { return 42; });
	assert(marks.count==1 && marks.blocked(42) && !marks.blocked(-1));
	tick();
	assert(!vm.thread(tid)->condResult);
	assert(!text.windowCount && !rules.darkness && rules.nearClip==.1f);
	assert(vm.globalFloat(4)==-1 && vm.globalFloat(8)==2 && vm.globalFloat(12)==3);
	tick();
	assert(!hud.customPosition && !rules.photoView && rules.carCamera==-1);
	vm.stopAllThreads(); assert(!marks.count);
	constexpr int lengths[]={5,3,3,4,3,4,3,3,2,1,2,3,5,6,1,1};
	for (int type=0;type<16;++type) {
		for (int n=0;n<lengths[type];++n) assert(scm::trainModel(type,n)>0);
		assert(scm::trainModel(type,lengths[type])==-1);
	}
	assert(scm::trainModel(12,4)==537 && scm::trainModel(13,5)==569);
	assert(scm::trainModel(8,1)==449 && scm::trainModel(11,2)==570);
	assert(scm::trainModel(-1,0)<0 && scm::trainModel(16,0)<0 && scm::trainModel(0,-1)<0);
	for (float sign:{-1.f,1.f}) {
		float speed=sign*.6f;
		for (int gap=200;gap>0;--gap) {
			const float v=scm::TrainControl::approach(speed,float(gap));
			assert(v*sign>0 && fabsf(v)<=fabsf(speed) && v*v<=gap*.0024f+.000001f);
			speed=v;
		}
	}
	scm::TrainControl train{false,true,.25f};
	assert(train.step(0,.125f)==.125f && train.step(.5f,.125f)==.375f);
	assert(train.step(.2f,.125f)==.25f);
}

static void testMissionActorAndCarCommands() {
	struct MissionHost : scm::Host {
		scm::ActorState actor{};
		scm::ScriptRadar radar;
		int actions = 0;
		scm::ScriptRadar* scriptRadar() override { return &radar; }
		void actorPolicy(int h,int op,bool on) override { assert(h==100 && op==0x0337); actor.invisible=!on; }
		void addArmour(int h,int n) override { assert(h==100); actor.addArmour(n); }
		void retainActor(int h) override { assert(h==100); actor.retained=true; }
		void retireActor(int h) override { assert(h==101); actor.retiring=true; }
		void senseRange(int h,float r) override { assert(h==-1 && r==42.f); actions |= 1; }
		void clearPedArea(const float* lo,const float* hi) override {
			assert(lo[0]==1 && lo[1]==2 && lo[2]==3 && hi[0]==4 && hi[1]==5 && hi[2]==6);
			actions |= 2;
		}
		void taskOffset(int h,int target,int ms,float r,float a) override {
			assert(h==100 && target==1 && ms==500 && r==3.f && a==-90.f);
			actions |= 4;
		}
		void carArea(int h,int area) override { assert(h==2 && area==10); actions |= 8; }
		void directDistance(int h,int n) override { assert(h==2 && n==50); actions |= 16; }
		void spinRotor(int h) override { assert(h==2); actions |= 32; }
		void paintjob(int h,int n) override { assert(h==2 && n==0); actions |= 64; }
		void removeTrains() override { actions |= 128; }
	} host;
	Builder b;
	auto one=[&](int op,int h) { b.op(op); b.pI8(h); };
	auto pair=[&](int op,int h,int n) { one(op,h); b.pI8(n); };
	auto compare=[&] { b.op(0x07D6); b.pLocal(0); b.pGlobal(0); one(1,0); };
	one(0x01C5,100); one(0x034F,101); pair(0x0337,100,0);
	pair(0x035F,100,60); pair(0x035F,100,75);
	one(0x060F,-1); b.pF32(42);
	b.op(0x042B); for (int x : {4,2,6,1,5,3}) b.pF32(x);
	pair(0x06A8,100,1); b.pI16(500); b.pF32(3); b.pF32(-90);
	pair(0x07B3,0,1); pair(0x0840,2,10); pair(0x0840,2,99);
	pair(0x04E0,2,50); one(0x0825,2); pair(0x06ED,2,0); b.op(0x06DB);
	b.op(0x02A7); b.pF32(7); b.pF32(8); b.pF32(9); b.pI8(5); b.pGlobal(4);
	b.op(0x0180); b.pGlobal(0);
	b.op(6); b.pLocal(0); b.pI8(0); compare();
	b.op(4); b.pGlobal(0); b.pI8(1); compare();
	b.op(4); b.pGlobal(0); b.pI8(0); compare();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick() && host.actions==255 && vm.groups().entries[0].allocator==1);
	assert(host.actor.retained && host.actor.retiring && host.actor.invisible && host.actor.armour==100);
	assert(host.actor.absorb(40)==0 && host.actor.absorb(75)==15 && host.actor.armour==0);
	assert(host.actor.opacity()==31);
	host.actor.fadeMs=250;
	assert(host.actor.opacity()==16);
	auto* m=host.radar.get(vm.globalInt(4));
	assert(m && m->display==3 && m->handle==5 && m->z==9 && host.radar.visible(*m));
	assert(!tick() && !host.radar.visible(*m));
	assert(tick() && host.radar.visible(*m));
	host.radar.reset(true); assert(host.radar.visible(*m));
	host.radar.reset(); assert(!host.radar.visible(*m));
}

static void testDriverAndAudioPolicies() {
	struct AudioHost : scm::Host {
		scm::LanePolicy lane{};
		bool hold=false, keep=false, mute=false, active[7]{};
		float actor=4, car=8, x[7]{};
		int bank[7]{}, sample[7]{};
		void actorPolicy(int h,int op,bool on) override {
			assert(h==100);
			(op==0x0350 ? hold : keep) = on;
		}
		void carPolicy(int h,int op,bool on) override {
			assert(h==2);
			if (op==0x0A1C) mute=on;
			else lane.set(op,on);
		}
		bool getCharPos(int h,float& a,float& b,float& c) override {
			a=actor; b=c=0; return h==100;
		}
		bool getCarPos(int h,float& a,float& b,float& c) override {
			a=car; b=c=0; return h==2;
		}
		bool scriptAudioAvailable() override { return true; }
		bool sampleReady(int,int) override { return true; }
		bool playVoice(int i,int b,int s,const float* pos) override {
			assert(pos && i>0 && i<7);
			active[i]=true; x[i]=pos[0]; bank[i]=b; sample[i]=s;
			return true;
		}
		void positionVoice(int i,const float* pos) override { x[i]=pos[0]; }
		bool voicePlaying(int i) override { return active[i]; }
		void stopVoice(int i) override { active[i]=false; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto pair = [&](int op,int h,int arg) { b.op(op); b.pI8(h); b.pI16(arg); };
	auto point = [&](int event) { b.op(0x097A); b.pF32(21); b.pF32(22); b.pF32(23); b.pI16(event); };
	pair(0x0350,100,1); pair(0x0961,100,1); pair(0x0466,2,1); pair(0x0A1C,2,1);
	pair(0x03CF,1,2001); pair(0x0949,1,100);
	b.op(0x03D1); b.pI8(1); wait();
	wait();
	pair(0x0714,2,1); pair(0x0466,2,0); pair(0x073B,2,1);
	pair(0x0A16,1,2); wait();
	wait();
	pair(0x097C,1,1); pair(0x073B,2,0); pair(0x0714,2,0);
	pair(0x097B,1,1032); pair(0x09F1,100,2002); wait();
	pair(0x09F7,2,2003); point(1000); wait();
	b.op(0x03D7); b.pI8(1); b.pF32(17); b.pF32(2); b.pF32(3);
	pair(0x0949,1,99); point(1001); point(2004); wait();
	b.op(0x040D); b.pI8(1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(-1,11,0,0)==1);
	const int tid=vm.startThread(0);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick();
	assert(host.hold && host.keep && host.mute && host.lane.scale()<1 && host.x[1]==4);
	host.actor=6; tick(); assert(host.x[1]==6);
	tick(); assert(host.x[1]==8 && host.lane.scale() > 1 && host.lane.scale(true) < -1);
	host.car=9; tick(); assert(host.x[1]==9);
	tick(); assert(host.x[1]==11 && host.lane.scale()==1);
	assert(host.bank[5]==310 && host.sample[5]==1 && host.x[5]==11 && host.x[6]==6);
	vm.entityRemoved(scm::Parent::Char,100);
	host.actor=33; host.active[5]=false;
	tick(); assert(vm.rules().muteHelis && host.x[5]==9 && host.x[6]==6);
	host.active[6]=false;
	tick(); assert(!vm.rules().muteHelis && host.x[1]==17 && host.x[6]==21);
	tick(); assert(!host.active[1] && host.active[5]);
	vm.stopAllThreads();
	assert(!host.active[5] && !host.active[6]);
}

static void testFireAndParticles() {
	using Fx = scm::WorldEffects;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto xyz = [&] { b.pF32(1); b.pF32(2); b.pF32(3); };
	auto fire = [&] { b.op(0x02CF); xyz(); b.pI8(1); b.pI8(2); b.pGlobal(0); };
	auto create = [&] { b.op(0x064B); b.pShortStr("SMOKE"); xyz(); b.pI8(1); b.pGlobal(16); };
	auto run = [&](int op,int offset) { b.op(op); b.pGlobal(offset); wait(); };
	b.op(0x0828); b.pI8(1);
	fire();
	b.op(0x06F5); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	run(0x0973,0);
	b.op(0x0980); xyz(); b.pF32(0.75f);
	run(0x02D0,0);
	b.op(0x02D1); b.pGlobal(0);
	run(0x0973,0);
	fire(); b.op(0x0986); wait();
	fire(); b.op(0x031A); create(); wait();
	run(0x064C,16); run(0x064E,16); run(0x064C,16); run(0x0650,16);
	create(); run(0x064F,16);
	create(); run(0x0976,16);
	fire(); run(0x02D0,0);
	b.op(0x00D8); wait();
	b.op(0x004E);

	scm::Host host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid = vm.startThread(0);
	auto tick = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	auto& pool = vm.effects;
	assert(tick());
	const int h = vm.globalInt(0);
	assert(pool.find(h,true) && !pool.find(h,false));
	assert(vm.globalFloat(4)==1 && vm.globalFloat(8)==2 && vm.globalFloat(12)==3);
	pool.extinguish(1,2,3,1,1);
	pool.extinguish(1,2,5,1,0);
	assert(pool.find(h,true)->playing);
	pool.tick(1500); pool.tick(1500);
	assert(pool.slots[1].playing && !pool.slots[2].playing);
	assert(tick() && !pool.find(h,true)->playing && pool.slots[1].playing);
	assert(!tick() && !pool.find(h,true));
	tick();
	assert(!pool.find(vm.globalInt(0),true) && pool.slots[0].playing);
	pool.tick(3000);
	assert(!pool.slots[0].playing && !pool.slots[1].playing);
	tick();
	assert(!pool.find(vm.globalInt(0),true));
	const int fx = vm.globalInt(16);
	auto* s = pool.find(fx,false);
	assert(s && s->kind == Fx::Smoke && !s->playing && s->unbounded);
	tick(); assert(s->playing);
	tick(); assert(!s->playing && s->remaining);
	pool.tick(300); assert(pool.find(fx,false) && !s->remaining);
	tick(); assert(s->playing);
	tick(); assert(!pool.find(fx,false) && s->remaining);
	pool.tick(300); assert(s->kind == Fx::Free);
	tick(); assert(!pool.find(vm.globalInt(16),false) && s->playing);
	pool.tick(1200); assert(s->kind == Fx::Free);
	tick(); assert(!pool.find(vm.globalInt(16),false) && s->kind == Fx::Free);
	assert(!tick() && pool.find(vm.globalInt(0),true) && !pool.find(h,true));
	tick(); assert(!pool.find(vm.globalInt(0),true));
	for (int i=0; i<Fx::Count; ++i) assert(pool.start(1,2,3,0,false,0));
	assert(!pool.start(1,2,3,0,false,0));
	vm.stopAllThreads();
	assert(pool.slots[0].kind == Fx::Free);
}

static void testScriptPlacementsAndGroups() {
	struct PlacementHost : scm::Host {
		int flags = 0, seat = -1, removed = 0;
		bool skip = false;
		bool skipPressed() override { return skip; }
		void setIpl(const char* name,bool on,bool discreet) override {
			assert(!strcmp(name,"CARTER"));
			flags = flags*10 + (on ? 1 : discreet ? 3 : 2);
		}
		int randomPed(float x,float y,float z,uint32_t) override {
			assert(x==1 && y==2 && z==3);
			return 100;
		}
		int findPed(const char* label,float x,float y,float z,float radius,unsigned mask,uint32_t) override {
			if (label) { assert(!strcmp(label,"GAN1") && mask==5); return 101; }
			assert(mask==2 && x==1 && y==2 && z==3 && radius==7);
			return 102;
		}
		bool getCarPos(int h,float& x,float& y,float& z) override { x=1; y=2; z=3; return h==5; }
		void warpPassenger(int h,int car,int s) override { assert(h==100 && car==5); seat=s; }
		int passengerCar(int) override { return seat==2 ? 5 : 0; }
		void deleteChar(int h) override { assert(h==100); ++removed; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto xyz = [&] { b.pF32(1); b.pF32(2); b.pF32(3); };
	auto label = [&](int type,int index) { b.u8(type); b.u16(index); };
	auto word = [&](const char* s) { b.u8(14); b.u8(strlen(s)); while (*s) b.u8(*s++); };
	for (int op : {0x776,0x778,0x777}) { b.op(op); word("CARTER"); }
	b.op(0x376); xyz(); b.pGlobal(0);
	b.op(0x2dd); word("GAN1"); b.pI8(1); b.pI8(0); b.pI8(1); b.pGlobal(4);
	b.op(0x73f); xyz(); b.pF32(7); b.pI8(0); b.pI8(1); b.pI8(0); b.pGlobal(8);
	b.op(0x561); b.pI8(5); b.pI8(2); b.pGlobal(12);
	b.op(0x561); b.pI8(5); b.pI8(1); b.pGlobal(16);
	b.op(0x6ae); b.pI8(0); b.pGlobal(20);
	b.op(0x74a); b.pGlobal(20); b.pI8(41); b.pI16(908);
	for (int i=0; i<4; ++i) b.pF32(10);
	b.pI8(0); b.pI8(1);
	b.op(0x7e6); b.pGlobal(20); b.pGlobal(24);
	b.op(0x749); b.pGlobal(20); b.pI8(41);
	b.op(0x6ad); b.pI8(0); b.pGlobal(24);
	b.op(0x6d1); label(16,32); word("0123456789abcdef");
	b.op(0x6d2); label(17,0); word("0123456789abcdef");
	b.op(0x8f9); label(16,32); word("0123456789abcdef"); wait();
	b.op(0x8fa); label(17,0); word("0123456789abcdeg"); wait();
	b.op(0x65c); b.pGlobal(24);
	b.op(0x707); b.pI32(0);
	const auto offset = b.pos()-4;
	b.op(1); b.pI16(5000);
	b.op(4); b.pGlobal(48); b.pI8(1);
	b.patchI32(offset,-(int)b.pos());
	b.op(0x701); wait();
	b.op(4); b.pGlobal(52); b.pI8(1);
	b.op(0x4e);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&]{ vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick());
	assert(host.flags==132 && vm.globalInt(0)==100 && vm.globalInt(4)==101 && vm.globalInt(8)==102);
	assert(vm.globalInt(12)==100 && !vm.globalInt(16) && host.removed==1);
	const int a=vm.globalInt(20), copy=vm.globalInt(24);
	assert(a && copy && a!=copy && vm.groups().entries[0].decision==copy);
	assert(vm.eventTask(a,41,1,false,0)==200 && vm.eventTask(copy,41,1,false,0)==908);
	assert(vm.eventTask(copy,41,1,true,0)==200);
	assert(!tick());
	tick();
	assert(!vm.groups().entries[0].decision && vm.thread(tid)->skipArmed);
	host.skip=true;
	tick();
	assert(!vm.thread(tid)->skipArmed && !vm.globalInt(48));
	tick();
	assert(vm.globalInt(52)==1 && !vm.thread(tid)->active);
}

static void testCityAndPlayerCommands() {
	struct CityHost : scm::Host {
		int lang = 0, refresh = 0, attached = 0;
		scm::Clothes look{};
		int language() override { return lang; }
		int cityAt(float x,float,float) override { return x>0 ? 3 : 2; }
		int populationZone(float,float) override { return 11; }
		void refreshPopulation(bool reset) override { refresh += reset ? 10 : 1; }
		void getPlayerPos(float& x,float& y,float& z) override { x=-2400; y=-1700; z=14; }
		bool inZone(const char* key,float x,float y,float z,bool info) override {
			return x==-2400 && y==-1700 && z==14 && !strcmp(key,info ? "GAN" : "GAN1");
		}
		void readClock(scm::ClockSnapshot& c) override { c.weekday=5; }
		void attachModelAnimation(int id,const char* name) override { if (!strcmp(name,"DEALER")) attached=id; }
		void buildClothes(const scm::Clothes& c) override { look=c; }
		bool hasItem(int,int type) override { return type==43; }
	} host;
	Builder b;
	auto one = [&](int op,int n){ b.op(op); b.pI8(n); };
	auto wait = [&] { one(1,0); };
	b.op(0x07d0); b.pGlobal(0);
	b.op(0x07EF); b.pF32(1); b.pF32(2); b.pF32(3); b.pGlobal(4);
	one(0x0842,0); b.pGlobal(8);
	b.op(0x08D3); b.pGlobal(12);
	b.op(0x08CA); b.op(0x0a13);
	one(0x08e8,28); b.pShortStr("DEALER");
	one(0x06c8,1); one(0x06cf,1);
	one(0x827,1); b.pI8(2);
	b.op(0x363); b.pF32(3); b.pF32(0); b.pF32(0); b.pF32(1); b.pI8(-4); b.pI8(0);
	b.op(0x09fb); b.pGlobal(16);
	one(0x0491,1); b.pI8(43); wait();
	b.op(0x0a0f); wait();
	b.op(0x0a0f); wait();
	one(0x0154,1); b.pShortStr("GAN1"); wait();
	one(0x0583,0); b.pShortStr("GAN"); wait();
	one(0x0583,1); b.pShortStr("GAN"); wait();
	one(0x0154,99); b.pShortStr("GAN1"); wait();
	one(0x06DF,0);
	one(0x0583,0); b.pShortStr("GAN"); wait();
	b.op(0x0154,true); b.pI8(1); b.pShortStr("GAN1"); wait();
	one(0x087b,0); b.pShortStr("VEST"); b.pShortStr("vest"); b.pI8(0);
	b.op(0x0793);
	one(0x0784,0); b.pI32(1234); b.pI32(2345); b.pI8(0);
	one(0x070d,0);
	one(0x08f7,0); b.pI8(0); b.pGlobal(20); b.pGlobal(24);
	one(0x02d8,1); b.pI8(43); wait();
	b.op(0x0794); b.op(0x004e);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(-4,3,0,0)==1 && host.createObject(-5,3,0,0)==2);
	const int tid = vm.startThread(0);
	auto tick = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick());
	assert(vm.globalInt(0)==5 && vm.globalInt(4)==3 && vm.globalInt(8)==2 && vm.globalInt(12)==11);
	assert(host.refresh==11 && host.attached==28 && vm.missionHud().timerBars && vm.rules().riots);
	assert(!host.objects.get(1)->visible && host.objects.get(2)->detail==1);
	host.deleteObject(1);
	assert(!host.objects.get(2)->detail);
	host.lang=4;
	assert(tick() && !tick());
	assert(tick() && tick());
	assert(!tick() && !tick() && !tick() && tick());
	assert(!tick() && host.look.parts[0].texture==1234 && vm.globalInt(20)==1234 && vm.globalInt(24)==2345);
	tick();
	assert(host.look.parts[0].model==scm::Clothes::key("VEST"));
}

static void testGatePair() {
	struct GateHost : scm::Host {
		bool modelResident(int id) override { return resident && (id==-24 || id==-25); }
		float x=-5;
		int model=-1;
		bool resident=true, obstruction=false;
		bool ambientEvents() override { return true; }
		bool allowMapBrains() override { return true; }
		bool isPlayerInAnyCar() override { return model>=0; }
		scm::VehicleInfo occupiedVehicle(int) override {
			scm::VehicleInfo info{};
			info.model=model;
			return info;
		}
		bool nearbyGates(scm::ObjectPose (&p)[2]) override {
			for (int i=0;i<2;++i) {
				p[i].pos[1]=i ? 3.96f : -4.f;
				p[i].pos[2]=1.71f;
				p[i].rotate(0,0,90);
			}
			return resident;
		}
		void getPlayerPos(float& px,float& y,float& z) override { px=x; y=z=0; }
		bool objectBlocked(int,const scm::ObjectPose&) override { return obstruction; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openFile("game/data/script/main.scm") && vm.openScriptImg("game/data/script/script.img"));
	uint8_t buf[2048];
	for (int i=0;i<11;++i) assert(vm.indexEventBatch(i,buf,sizeof buf));
	auto& e=vm.events;
	auto tick=[&](int frames) {
		while (frames--) {
			vm.update(40,128);
			assert(!vm.hasForegroundThreads());
			assert(e.script==10 && e.brainThread>=0 && e.pairThread>=0 && e.owner!=e.pairOwner);
			assert(!vm.thread(e.brainThread)->faulted && !vm.thread(e.pairThread)->faulted);
		}
	};
	tick(5);
	auto* left=host.objects.get(e.owner);
	auto* right=host.objects.get(e.pairOwner);
	assert(left && right && left->collision && right->collision);
	assert(left->pos[1]==-4 && right->pos[1]==3.96f);
	host.x=5;
	tick(10);
	assert(left->pos[1]<-4 && right->pos[1]>4);
	tick(40);
	assert(left->pos[1]<-11.8f && right->pos[1]>11.6f);
	assert(!vm.globalSpace());
	host.x=25;
	host.obstruction=true;
	tick(10);
	assert(left->pos[1]<-11.8f && right->pos[1]>11.6f);
	host.obstruction=false;
	tick(45);
	assert(left->pos[1]==-4 && right->pos[1]==3.96f);
	host.resident=false;
	vm.update(1100);
	assert(!left->used && !right->used && e.pairThread<0 && e.brainThread<0 && !vm.isStreamedScriptLoaded(10));
	host.resident=true;
	host.x=-5;
	host.model=470;
	vm.update(5100);
	tick(45);
	assert(host.objects.get(e.owner)->pos[1]<-11.8f && host.objects.get(e.pairOwner)->pos[1]>11.6f);
	assert(vm.startMission(12)>=0 && e.brainThread<0 && e.pairThread<0);
	for (const auto& o:host.objects.slots) assert(!o.used);
	assert(vm.resetForLoad(false));
	// With room for just one leaf, roll back the whole pair.
	for (int i=0;i<scm::ObjectPool::Capacity-1;++i) assert(host.createObject(-3,0,0,0));
	vm.update(40);
	assert(e.brainThread<0 && e.pairThread<0 && !vm.isStreamedScriptLoaded(10));
	assert(host.objects.available()==scm::ObjectPool::Capacity);
	vm.shutdown();
	puts("PASS GATES_SCRIPT paired movement, obstruction, unloading and mission priority");
}

static void testFreeRoamServices() {
	struct Street : scm::Host {
		float x=2090,y=2405,z=10.82f;
		int created=0, cleared=0, released=0, stood=0;
		bool machine=false, borrowed=false;
		bool ambientEvents() override { return true; }
		bool allowMapBrains() override { return true; }
		void getPlayerPos(float& a,float& b,float& c) override { a=x; b=y; c=z; }
		void parkRandomCar(const scm::CarGenerator& g) override {
			assert(g.parkingLot && g.modelId==-1 && fabsf(g.z-z+1)<.01f);
			++created;
		}
		void clearParkedLot() override { ++cleared; }
		int nearbyMapShop(scm::ObjectPose& pose) override {
			pose.rotate(0,0,0);
			return machine ? -20 : 0;
		}
		int nearestIdlePed(float a,float b,float,float) override {
			assert(!borrowed && a==0 && b==-1);
			borrowed=true;
			return 100;
		}
		bool doesCharExist(int h) override { return h==1 || (h==100 && borrowed); }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		bool getCharPos(int h,float& a,float& b,float& c) override {
			if (h==1) getPlayerPos(a,b,c);
			else { a=c=0; b=-1; }
			return doesCharExist(h);
		}
		void taskStand(int actor,int) override { if (actor==100) ++stood; }
		void releaseChar(int actor) override { assert(actor==100 && borrowed); borrowed=false; ++released; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openFile("game/data/script/main.scm") && vm.openScriptImg("game/data/script/script.img"));
	uint8_t buf[2048];
	for (int i=0;i<11;++i) assert(vm.indexEventBatch(i,buf,sizeof buf));
	auto& e=vm.events;
	assert(e.shop(-20,36) && !e.shop(-20,37) && e.shop(-21,4900));
	const float decks[]={9.820f,14.117f,18.422f,22.719f,27.023f,31.320f,35.617f,39.922f,44.219f,48.523f};
	for (int i=0;i<10;++i) {
		host.z=decks[i]+1;
		vm.update(550);
		vm.update(550);
		assert(e.parkingLevel==i && host.created==3+6*i && host.cleared==i);
		assert(!vm.isStreamedScriptLoaded(70));
	}
	host.x=host.y=host.z=0;
	vm.update(550);
	assert(host.cleared==10 && e.parkingLevel==-1);
	for (int i=0;i<21;++i) {
		vm.visitRestaurant(scm::Vm::Restaurant(1+i%3));
		assert(vm.dining().attractor && vm.dining().model);
		vm.leaveRestaurant();
	}
	assert(scm::VoiceClip::speech(28,84).sample==106 && scm::VoiceClip::speech(254,83,3).sample==59);
	assert(scm::VoiceClip::speech(155,333).sample==32 && scm::VoiceClip::speech(155,333,9).sample==41);
	assert(!scm::VoiceClip::speech(155,324).bank && scm::VoiceClip::speech(179,323).bank==424);
	assert(scm::VoiceClip::speech(156,323).bank==412 && scm::VoiceClip::speech(156,323).sample==0);
	host.machine=true;
	host.y=-4;
	vm.update(1100);
	vm.update(33);
	vm.update(33);
	assert(e.customer==100 && host.stood==1);
	host.y=-1;
	vm.update(33);
	assert(!e.customer && host.released==1);
	e.allocate(8,-20,100,true,6,5);
	for (auto& b:e.brains) if (b.group==5) b.disabled=true;
	e.allocate(8,-20,100,true,6,5);
	assert(!e.shop(-20,1));
	vm.update(1100);
	assert(e.brainThread<0 && !host.borrowed);
	printf("  [PASS] CARPARK1 decks, FOODBRAINS counters, shop voices and ambient customers\n");
}

static void testFoodVendor() {
	struct CartHost : scm::Host {
		int money=10, hp=40, model=-22, created=0, deleted=0;
		bool live=false, loaded=false, ready=false, present=true, blocked=false, full=false;
		float px=4;
		bool ambientEvents() override { return true; }
		bool allowMapBrains() override { return true; }
		int nearbyMapShop(scm::ObjectPose& pose) override {
			pose.rotate(0,0,0);
			pose.pos[2]=1.12f;
			return present ? model : 0;
		}
		bool worldOccupied(const scm::AreaBox&,int mask) override { return blocked && (mask&scm::Sight::Chars); }
		bool prepareVendor(int id) override { assert(id==168); return ready; }
		int createChar(int type,int id,float x,float y,float z) override {
			assert(!live && type==4 && id==168 && x==-1 && y==0 && fabsf(z-.12f)<.001f);
			if (full) return 0;
			++created;
			live=true;
			return 100;
		}
		bool doesCharExist(int h) override { return h==1 || (h==100 && live); }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		void deleteChar(int h) override { assert(h==100 && live); live=false; ++deleted; }
		void releaseChar(int) override { assert(false); }
		void getPlayerPos(float& x,float& y,float& z) override { x=px; y=z=0; }
		void requestAnimation(const char* name) override { loaded=!strcmp(name,"VENDING"); }
		bool animationLoaded(const char*) override { return loaded; }
		void removeAnimation(const char*) override { loaded=false; }
		int getMoney() override { return money; }
		void addMoney(int d) override { money+=d; }
		int getPlayerHealth() override { return hp; }
		void setPlayerHealth(int n) override { hp=n; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openFile("game/data/script/main.scm") && vm.openScriptImg("game/data/script/script.img"));
	uint8_t buf[2048];
	for (int i=0;i<11;++i) assert(vm.indexEventBatch(i,buf,sizeof buf));
	auto& e=vm.events;
	auto tick=[&](unsigned ms=33) {
		vm.update(ms,128);
		assert(e.brainThread<0 || !vm.thread(e.brainThread)->faulted);
	};
	tick(); tick();
	assert(e.script==9 && !host.created && !vm.globalSpace());
	host.ready=true;
	tick();
	assert(host.live && host.created==1 && host.money==10);
	host.px=1;
	tick();
	assert(host.money==9 && host.hp==90 && !vm.globalSpace());
	tick(3100); tick(28000); tick();
	assert(host.money==9 && host.created==1);
	host.px=80;
	tick();
	assert(e.brainThread<0 && !host.live && host.deleted==1 && !host.loaded && !vm.isStreamedScriptLoaded(9));
	host.px=4;
	host.model=-21;
	host.blocked=true;
	tick(5100); tick();
	assert(!host.live && host.created==1);
	host.blocked=false;
	host.full=true;
	tick(5100); tick();
	assert(e.brainThread<0 && !host.live && host.money==9);
	host.full=false;
	tick(5100); tick();
	assert(host.live && host.created==2);
	host.present=false;
	tick(1100);
	assert(!host.live && host.deleted==2);
	host.present=true;
	host.model=-23;
	tick(5100); tick();
	assert(host.live && host.created==3);
	assert(vm.startMission(12)>=0 && !host.live && host.deleted==3);
	assert(!vm.isStreamedScriptLoaded(9) && !host.loaded);
	assert(vm.resetForLoad(false));
	tick(); tick();
	assert(host.live && host.created==4);
	assert(vm.resetForLoad(false) && !host.live && host.deleted==4);
	for (const auto& o:host.objects.slots) assert(!o.used);
	vm.shutdown();
	puts("PASS stock FOOD_VENDOR sale, cooldown, cart ownership and interruption");
}

static void testMapVending() {
	struct VendingHost : scm::Host {
		float px=0,y=-1,pz=0;
		bool present=true, pressed=false, loaded=false;
		int money=10, hp=50, model=-20;
		bool ambientEvents() override { return true; }
		bool allowMapBrains() override { return true; }
		int nearbyMapShop(scm::ObjectPose& pose) override {
			pose.rotate(0,0,0);
			return present ? model : 0;
		}
		void getPlayerPos(float& x,float& py,float& z) override { x=px; py=y; z=pz; }
		void setCharPos(int h,float x,float py,float z) override { assert(h==1); px=x; y=py; pz=z; }
		void requestAnimation(const char* name) override { loaded=!strcmp(name,"VENDING"); }
		bool animationLoaded(const char*) override { return loaded; }
		void removeAnimation(const char*) override { loaded=false; }
		bool isButtonPressed(int p,int b) override { return !p && b==15 && pressed; }
		int getMoney() override { return money; }
		void addMoney(int delta) override { money+=delta; }
		int getPlayerHealth() override { return hp; }
		void setPlayerHealth(int value) override { hp=value; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openFile("game/data/script/main.scm") && vm.openScriptImg("game/data/script/script.img"));
	uint8_t buf[2048];
	for (int i=0;i<11;++i) assert(vm.indexEventBatch(i,buf,sizeof buf));
	auto& e=vm.events;
	auto tick=[&] {
		vm.update(33,128);
		assert(e.brainThread<0 || !vm.thread(e.brainThread)->faulted);
	};
	tick();
	assert(e.brainThread>=0 && e.script==8 && host.objects.get(e.owner)->mapOwner);
	const int owner=e.owner;
	tick();
	assert(!vm.hasForegroundThreads() && !vm.globalSpace());
	assert(!strcmp(vm.missionHud().help.key,"SLOT_05") && !vm.rules().controls.enterExit);
	host.pressed=true;
	tick();
	host.pressed=false;
	assert(host.money==9);
	for (int i=0;i<150 && host.hp==50;++i) tick();
	assert(host.hp==80 && host.money==9);
	for (int i=0;i<15;++i) tick();
	for (const auto& o:host.objects.slots) assert(!o.used || o.mapOwner);
	host.y=10;
	tick();
	assert(e.brainThread<0 && !host.objects.get(owner) && !vm.isStreamedScriptLoaded(8));
	assert(vm.rules().controls.enterExit && !host.loaded && !vm.globalSpace());
	host.y=-1;
	vm.update(5100);
	tick();
	assert(e.brainThread>=0 && !vm.rules().controls.enterExit);
	host.present=false;
	vm.update(1100);
	assert(e.brainThread<0 && vm.rules().controls.enterExit && !vm.missionHud().help.active());
	host.present=true;
	vm.update(5100);
	tick();
	assert(e.brainThread>=0 && vm.startMission(12)>=0);
	assert(e.brainThread<0 && !host.loaded && vm.rules().controls.enterExit && !vm.missionHud().help.active());

	// A loaded campaign already owns MAIN's scratch words. Do not save
	// the machine's position, task handles or timer into that state.
	assert(vm.resetForLoad(true));
	vm.setGlobalInt(64,456);
	vm.setGlobalInt(292,789);
	host.model=-19;
	host.money=0;
	tick();
	tick();
	assert(!strcmp(vm.missionHud().help.key,"SLOT_04"));
	host.pressed=true;
	tick();
	assert(host.money==0 && host.hp==80);
	assert(vm.globalInt(64)==456 && vm.globalInt(292)==789);
	assert(vm.resetForLoad(false));
	assert(e.brainThread<0 && !host.loaded && !vm.isStreamedScriptLoaded(8));
	for (const auto& o:host.objects.slots) assert(!o.used);
	vm.shutdown();
	puts("PASS stock VENDING_MACHINE purchase, unload and mission priority");
}

static void testWorldEvents() {
	struct EventHost : scm::Host {
		float px = 0, actorX = 0, heading = 0;
		bool walking = false, air = false;
		int created = 0, money = 0, pieces = 0, duration = 0;
		bool ambientEvents() override { return true; }
		void getPlayerPos(float& x,float& y,float& z) override { x=px; y=z=0; }
		int wantedLevel() override { return 2; }
		bool driving=true;
		bool isPlayerInAnyCar() override { return driving; }
		bool setPiece(const scm::WorldEvents::Piece& p) override { ++pieces; return p.type == 3; }
		int stuntVehicle(bool& flying) override { flying=air; return 2; }
		void addMoney(int amount) override { money+=amount; }
		int createChar(int, int, float x, float, float) override { actorX=x; ++created; return 100; }
		bool doesCharExist(int h) override { return h==100; }
		bool isCharDead(int) override { return false; }
		int actorType(int) override { return 4; }
		void setCharHeading(int,float h) override { heading=h; }
		bool getCharPos(int,float& x,float& y,float& z) override { x=actorX; y=z=0; return true; }
		void taskWalk(int,float,float,float,int,int,int) override { walking=true; }
		bool walkingToGoal(int) override { return walking; }
		void taskStand(int,int ms) override { duration=ms; walking=false; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto query = [&] { b.op(0x642); b.pI8(100); b.pGlobal(4); wait(); };
	auto create = [&](int type) {
		b.op(0x621); b.pI8(type); b.pI8(42); b.pGlobal(4); b.pI8(0); b.pGlobal(8);
	};
	b.op(0x615); b.pGlobal(0);
	b.op(0x5BA); b.pI8(-1); b.pI16(700);
	b.op(0x616); b.pGlobal(0);
	b.op(0x61D); b.pF32(8); b.pF32(0); b.pF32(0); b.pF32(45); b.pF32(1); b.pGlobal(0); b.pGlobal(4);
	b.op(0x61B); b.pGlobal(0);
	b.op(0x680); b.pGlobal(4); b.pI8(4);
	create(5); wait();
	create(4); query();
	b.op(0x74C); b.pI8(100); b.pGlobal(4); query();
	query();
	b.op(0x61E); b.pGlobal(4); query();
	b.op(0x7D3); b.pI8(4); b.pShortStr("A");
	b.op(0x884); b.pI8(6); b.pShortStr("A");
	b.op(0x928); b.pI8(8); b.pI8(22); b.pI8(60);
	b.op(0x929); b.pI8(9); b.pI8(-3); b.pI8(90); b.pF32(8); b.pI8(-1);
	b.op(0x4F8); b.pI8(3);
	for (float n : {2,2,-2,-2,8,8,0,0,9,9,0,0}) b.pF32(n);
	b.op(0x814);
	for (float n : {0,0,0,2,2,2,20,0,0,2,2,2,8,8,8}) b.pF32(n);
	b.pI16(500); wait(); b.op(0x4e);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid = vm.startThread(0);
	assert(tid>=0);
	auto tick = [&] { vm.update(33); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	tick();
	assert(!host.created && !vm.globalInt(8));
	assert(tick() && host.created==1 && vm.globalInt(8)==100);
	host.actorX=0;
	assert(!tick() && host.walking);
	host.actorX=8;
	assert(tick() && host.heading==45 && host.duration==700);
	assert(!tick());
	tick();
	auto& e = vm.events;
	assert(e.named("A",false)==4 && e.named("A",true)==6);
	assert(e.brainCount==2 && e.brains[1].model==-3 && e.brains[1].radius==8);
	assert(e.pieceCount==1 && e.jumpCount==1);
	for (int i=0; i<2; ++i) {
		host.px=0; host.air=true; tick();
		host.px=20; host.air=false; tick();
		assert(host.money==500);
	}
	assert(host.pieces==1);
	using P=scm::WorldEvents::Piece;
	static_assert(sizeof(P)==26);
	for (int type=1;type<=8;++type) {
		P p{}; p.type=type;
		assert(!p.eligible(0,true) && !p.eligible(0,false));
		assert(p.foot()==(type==4 || type==5));
		assert(p.units()==((type==2 || type==3 || type==4) ? 1 : 2));
		assert(p.eligible(1,false)==(type==1 || type==4 || type==5 || type==8));
		assert(p.eligible(1,true)==p.foot());
		assert(p.eligible(2,true)==(type!=1 && type!=8));
	}
	const float other[12]={18,-2,22,2,24,4,20,0};
	assert(e.add(false,3,other) && e.add(false,3,other) && e.pieceCount==2);
	for (int i=0;i<6;++i) tick();
	assert(host.pieces==2 && e.pieces[0].cooldown && e.pieces[1].cooldown);
	host.px=0;
	for (int i=0;i<100;++i) tick();
	assert(host.pieces==2);
	for (int i=0;i<26;++i) tick();
	assert(host.pieces==3);
	host.px=20; host.driving=false;
	vm.stopAllThreads();
	assert(!e.pieceCount && !e.brainCount && !e.jumpCount);
	assert(vm.openFile("game/data/script/main.scm") && vm.openScriptImg("game/data/script/script.img"));
	const int h = host.createObject(-3,20,0,0);
	e.allocate(0,-3,80,true,10,-1);
	vm.update(16,0); // inspect before the first instruction of the real script
	assert(e.brainThread >= 0 && e.owner==h && vm.thread(e.brainThread)->locals[0].i==h);
	assert(!vm.hasForegroundThreads());
	vm.entityRemoved(scm::Parent::Object,h);
	vm.update(16,0);
	assert(e.brainThread<0 && !vm.isStreamedScriptLoaded(0));

}

static void testWorldPickups() {
	using P = scm::Pickups;
	struct PickupHost : scm::Host {
		bool getCharPos(int, float& x, float& y, float& z) override { x=1; y=2; z=3; return true; }
	} host;
	Builder b;
	auto xyz = [&](int op, int x) { b.op(op); b.pF32(x); b.pF32(2); b.pF32(3); };
	xyz(0x517, 1); b.pShortStr("LOCK"); b.pGlobal(0);
	xyz(0x518, 5); b.pI16(250); b.pShortStr("SALE"); b.pGlobal(4);
	xyz(0x959, 10); b.pGlobal(8);
	xyz(0x958, 15); b.pGlobal(12);
	xyz(0x95A, 20); b.pGlobal(16);
	xyz(0x2E1, 25); b.pI16(400); b.pI8(1); b.pGlobal(20);
	xyz(0x4A6, 30); b.pI16(300); b.pI16(100); b.pGlobal(24);
	b.op(0x94A); b.pGlobal(24); b.pI16(200);
	b.op(0x65B); b.pGlobal(16);
	for (int i = 28; i < 40; i += 4) b.pGlobal(i);
	b.op(0x4A5); b.pI8(1);
	for (int i = 40; i < 52; i += 4) b.pGlobal(i);
	xyz(0x48C, 10); b.op(1); b.pI8(0);
	xyz(0x9DA, 25); b.op(1); b.pI8(0); b.op(0x4e);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto& pool = host.pickups;
	for (int i = 0; i < 2; ++i) {
		vm.update(16);
		assert(vm.thread(tid)->condResult && !vm.thread(tid)->faulted);
	}
	assert(vm.globalFloat(28) == 20 && vm.globalFloat(36) == 3 && vm.globalFloat(48) == 3.5f);
	assert(pool.get(vm.globalInt(12))->kind == P::Snapshot);
	int money = 249;
	assert(!pool.buy(vm.globalInt(0)-1, money) && !pool.buy(vm.globalInt(4)-1, money));
	money = 500;
	assert(pool.buy(vm.globalInt(4)-1, money) && !pool.buy(vm.globalInt(4)-1, money) && money == 250);
	const int id = vm.globalInt(24)-1;
	pool.accrue(id,720);
	assert(pool.extra[id-P::Stock].amount == 100);
	pool.accrue(id,4320);
	assert(pool.extra[id-P::Stock].amount == 300);
	host.removePickup(vm.globalInt(20));
	assert(!pool.at(25,2,3,0,true,0));
}

static void testVehicleCommands() {
	struct TrafficHost : scm::Host {
		int calls=0;
		void setCarStatus(int h,int state) override { assert(h==3 && state==4); ++calls; }
		void clearCars(const float* lo,const float* hi) override {
			for (int i=0;i<3;++i) assert(lo[i]==-i-1 && hi[i]==i+1);
			++calls;
		}
		void tempDrive(int actor,int car,int action,int ms) override {
			assert(car==3 && (actor==100 ? action==13 && ms==500 : !actor && action==1 && ms==250));
			++calls;
		}
		int driverOf(int car) override { assert(car==3); return 100; }
		void taskDrive(int actor,int h,float x,float y,float z,float speed) override {
			assert(actor==100 && h==3 && x==10 && y==20 && z==30 && speed==10); ++calls;
		}
		void forceCar(int car,const float* f,const float* p) override {
			assert(car==3 && f[0]==1 && f[1]==-2 && f[2]==3 && p[0]==-1 && p[1]==2 && p[2]==-3);
			++calls;
		}
		void followCar(int car,int target,float gap) override { assert(car==3 && target==4 && gap==12); ++calls; }
		int blockingCar(int h) override { return h==3 ? 4 : -1; }
		void leaveAtSeat(int h,int car) override { assert(h==100 && car==3); ++calls; }
		bool carsTouching(int a,int b) override { assert(a==3 && b==4); ++calls; return true; }
	} host;
	Builder b;
	auto pair=[&](int op,int a,int c) { b.op(op); b.pI8(a); b.pI8(c); };
	pair(0x03A2,3,4);
	b.op(0x03BA);
	for (int i:{1,-2,3,-1,2,-3}) b.pF32(i);
	pair(0x0477,3,1); b.pI16(250);
	pair(0x06C7,100,3); b.pI8(13); b.pI16(500);
	b.op(0x0704); b.pI8(3); b.pF32(10); b.pF32(20); b.pF32(30);
	b.op(0x07D5); b.pI8(3);
	for (int i:{1,-2,3,-1,2,-3}) b.pF32(i);
	pair(0x07F8,3,4); b.pF32(12);
	pair(0x07F8,3,3); b.pF32(1);
	b.op(0x0987); b.pI8(3); b.pGlobal(4);
	b.op(0x0987); b.pI8(7); b.pGlobal(8);
	pair(0x09C9,100,3);
	for (int i=0;i<2;++i) {
		b.op(0x09CB,i!=0); b.pI8(3); b.pI8(i ? 3 : 4);
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(12+4*i); b.pI8(1);
		b.patchI32(skip,b.pos());
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16,128);
	assert(host.calls==9 && vm.globalInt(4)==4 && vm.globalInt(8)==-1);
	assert(vm.globalInt(12)==1 && vm.globalInt(16)==1);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	scm::TempDrive temp{};
	struct Pad { float steer,accel,brake,pitch,yaw; bool handbrake,horn; } pad{};
	temp.set(13,500);
	temp.controls(pad,0);
	assert(pad.steer==-1 && pad.brake==1 && !pad.accel);
	for (int i=0;i<29;++i) temp.tick();
	assert(temp.ticks==1);
	temp.tick(); assert(!temp.ticks && !temp.action);
	temp.set(1,-1); temp.tick(); temp.controls(pad,0);
	assert(temp.ticks && pad.handbrake && !pad.brake);
	temp.set(0,0); assert(!temp.ticks);
	float p[]={0,0,0},f[]={0,1,0},r[]={1,0,0},other[]={0,6,0};
	float gap=12,side=0;
	bool opposing=false;
	assert(scm::inLane(p,f,r,other,f,gap,side,opposing) && gap==6);
	other[1]=4; other[2]=5;
	assert(!scm::inLane(p,f,r,other,f,gap,side,opposing));
	other[2]=0; other[0]=4;
	assert(!scm::inLane(p,f,r,other,f,gap,side,opposing));
	auto goal=scm::escortGoal(scm::Escort::Rear,p,p,r,f,0,12);
	assert(goal.y==-12 && goal.speed==0);
	puts("  [PASS] SCM traffic commands, timed controls, follow distance and lane clearance");
}

static void testExactTeleports() {
	struct ExactHost : MockHost {
		int moves=0, carMoves=0;
		float followerX=0, followerY=0, followerZ=0, carZ=0;
		bool doesCharExist(int h) override { return h==1 || (h>=100 && h<=105); }
		bool isCharDead(int h) override { return h==101; }
		bool canWarpFollower(int h, bool waiting) override { return h!=102 && !waiting; }
		int charArea(int h) override { return h==103 ? 4 : 0; }
		int passengerCar(int h) override { return h==104 ? 7 : 0; }
		float charLift(int) override { return .75f; }
		void setCharPos(int h,float x,float y,float z) override {
			if (h==1) { setPlayerPos(x,y,z); return; }
			assert(h==100);
			followerX=x; followerY=y; followerZ=z; ++moves;
		}
		void setCarExact(int h,float x,float y,float z) override {
			assert(h==7 && x==12 && y==-16);
			carZ=z; ++carMoves;
		}
	} host;
	Builder b;
	auto move=[&](int op,int id,float z) {
		b.op(op); b.pI8(id); b.pF32(12); b.pF32(-16); b.pF32(z);
	};
	auto wait=[&] { b.op(1); b.pI8(0); };
	move(0x0972,1,40.25f); wait();
	move(0x09BC,1,47.25f); wait();
	move(0x0972,1,50.25f); wait();
	move(0x0972,104,-2.25f); wait();
	move(0x088C,7,8.125f);
	move(0x088C,7,NAN); move(0x088C,7,32768);
	move(0x0972,1,INFINITY); move(0x0972,1,-32768); move(0x0972,110,0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	for (int i=100;i<=104;++i) assert(vm.groups().assign(0,i,false));
	vm.update(16);
	assert(host.pz==39.5f && host.moves==1 && host.followerZ==host.pz);
	assert(fabsf(host.followerX-12.8f)<.001f && fabsf(host.followerY+16.8f)<.001f);
	vm.update(16);
	assert(host.pz==46.5f && host.moves==1);
	vm.groups().waiting=true;
	vm.update(16);
	assert(host.pz==49.5f && host.moves==1);
	vm.update(16);
	assert(host.carMoves==1 && host.carZ==-2.25f);
	vm.update(16);
	assert(host.carMoves==2 && host.carZ==8.125f && host.pz==49.5f);
	assert(!vm.stats().activeThreads && !vm.stats().unknownOpcodes && !vm.stats().stubbedOpcodes);
	puts("  [PASS] exact character and car origins, followers, seats and invalid coordinates");
}

static void testActorMotion() {
	struct MotionHost : scm::Host {
		scm::ActorStep step{};
		float x=0,y=0,z=0,heading=0;
		int moves=0;
		bool doesCharExist(int h) override { return h==1 || h==100 || h==101; }
		int actorType(int h) override { return h==100 ? 6 : 0; }
		int swimState(int h) override { return h==1 ? 4 : 0; }
		float charLift(int h) override { assert(h==100); return .75f; }
		float getGroundZ(float,float,float) override { return 5; }
		bool getCharPos(int h,float& a,float& b,float& c) override {
			a=x; b=y; c=z;
			return h==100;
		}
		void setCharPos(int h,float a,float b,float c) override {
			assert(h==100);
			x=a; y=b; z=c; ++moves;
		}
		bool charsNear(int h,float radius) override { return h==100 && radius>=5; }
		void setCharVelocity(int h,const float* v) override {
			assert(h==100);
			step.set(v,1.f/60);
		}
		void charVelocity(int h,float (&v)[3]) override {
			if (h==100) step.velocity(1.f/60,v);
			else Host::charVelocity(h,v);
		}
		void setCharHeading(int h,float deg) override {
			if (h==1) { assert(deg==0); return; }
			assert(h==100); heading=deg;
		}
		int passengerCar(int h) override { return h==101 ? 3 : 0; }
		bool getCarPos(int car,float& a,float& b,float& c) override {
			a=60; b=70; c=80; return car==3;
		}
		void carVelocity(int car,float (&out)[3]) override { assert(car==3); out[1]=7; }
	} host;
	Builder b;
	auto set=[&](int op,int h,float x,float y,float z) {
		b.op(op); b.pI8(h); b.pF32(x); b.pF32(y); b.pF32(z);
	};
	auto read=[&](int op,int h,int off,int count=1) {
		b.op(op); b.pI8(h);
		for (int i=0;i<count;++i) b.pGlobal(off+4*i);
	};
	auto near=[&](int h,float r,bool neg,int off) {
		b.op(0x06FF,neg); b.pI8(h); b.pF32(r);
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	set(0x08C7,100,10,20,8);
	read(0x0819,100,4);
	set(0x0972,100,11,22,12);
	read(0x0889,100,8,3);
	read(0x089F,100,20); read(0x0966,1,24);
	set(0x083C,100,-4,2,.5f); read(0x083D,100,28,3);
	set(0x083E,100,0,0,450); set(0x083E,1,-20,30,0);
	set(0x083C,101,9,8,7);
	read(0x083D,101,40,3); read(0x0889,101,52,3);
	near(100,5,false,64); near(100,-1,true,68); near(120,8,true,72);
	read(0x089F,120,76); read(0x0889,120,80,3);
	set(0x0972,120,1,2,3);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16,128);
	assert(host.moves==2 && host.z==11.25f && host.heading==90);
	assert(vm.rules().playerTiltX==-20 && vm.rules().playerTiltY==30);
	assert(vm.globalFloat(4)==3 && vm.globalFloat(8)==11 && vm.globalFloat(12)==22 && vm.globalFloat(16)==12);
	assert(vm.globalInt(20)==6 && vm.globalInt(24)==4);
	assert(vm.globalFloat(28)==-4 && vm.globalFloat(32)==2 && vm.globalFloat(36)==.5f);
	assert(!vm.globalFloat(40) && vm.globalFloat(44)==7 && !vm.globalFloat(48));
	assert(vm.globalFloat(52)==60 && vm.globalFloat(56)==70 && vm.globalFloat(60)==80);
	assert(vm.globalInt(64) && vm.globalInt(68) && vm.globalInt(72) && vm.globalInt(76)==-1);
	assert(!vm.globalFloat(80) && !vm.globalFloat(84) && !vm.globalFloat(88));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	const float push[]={6,-3,0};
	host.step.set(push,1.f/60);
	float x=0,y=0;
	host.step.slide(x,y,2,1.f/60);
	assert(x>.18f && x<.19f && y==-.5f*x);
	puts("  [PASS] character motion, origin offsets, proximity, swim state and seated queries");
}

static void testMarkerAndHudCommands() {
	using R=scm::ScriptRadar;
	using V=scm::HudVisibility;
	struct RadarHost : scm::Host {
		R radar;
		R* scriptRadar() override { return &radar; }
		int addBlipForChar(int h) override { return radar.add(R::Char,h,1,2,3,7); }
		int nearestEntry(float x,float y,float radius) override {
			if (radius < 0) return -1;
			assert(x==4 && y==5 && radius==6);
			return 9;
		}
	} host;
	Builder b;
	auto one=[&](int op,int value){ b.op(op); b.pI8(value); };
	auto marker=[&](int offset) {
		b.op(0x0A40); b.pF32(10); b.pF32(-20); b.pF32(30); b.pI8(6); b.pGlobal(offset);
	};
	one(0x03E7,V::Health); one(0x09A3,1); one(0x08A8,1); one(0x0A2C,1);
	one(0x0888,100); b.pGlobal(4);
	one(0x07BF,1); b.pI8(1);
	one(0x08DC,1); b.pF32(4); b.pF32(5); b.pF32(6);
	b.op(0x0570); b.pF32(7); b.pF32(8); b.pF32(9); b.pI8(0); b.pGlobal(16);
	marker(8);
	one(1,0);
	one(0x08DC,1); b.pF32(4); b.pF32(5); b.pF32(-1);
	b.op(0x0A41); b.pGlobal(8);
	marker(12);
	b.op(0x0A41); b.pGlobal(8); // stale handle
	one(1,0);
	one(0x03E7,-1); one(0x09A3,0); one(0x08A8,0); one(0x0A2C,0);
	one(1,0);
	one(0x09A3,1); one(0x08A8,1); one(0x0A2C,1);
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	const auto& v=vm.visibility();
	auto& r=host.radar;
	const auto& s=vm.userMarkers.slots[0];
	assert(v.hidden()==V::Health && v.crosshair && v.distantMarkers && v.subtitlesBeforeFade);
	assert(vm.globalInt(4)==1 && r.get(1)->target==R::Char && r.get(1)->display==3 && r.get(1)->always && r.get(1)->entry==9);
	assert(r.get(2)->shortRange && r.get(2)->target==R::Contact);
	assert(s.handle && s.handle==vm.globalInt(8) && s.x==10 && s.y==-20 && s.z==30 && s.colour==6);
	r.detach(R::Char,100);
	assert(r.get(1)->target==R::Coord && !r.get(1)->handle);
	vm.update(250);
	assert(r.get(1)->entry==-1 && r.get(1)->x==1 && r.get(1)->y==2);
	assert(v.hidden()==V::None && v.flashMs==1750);
	assert(s.handle==vm.globalInt(12) && s.handle!=vm.globalInt(8));
	vm.update(16);
	assert(!v.crosshair && !v.distantMarkers && !v.subtitlesBeforeFade && !v.flashMs);
	vm.update(16);
	assert(!s.handle && !r.get(1) && !v.crosshair && !v.distantMarkers && !v.subtitlesBeforeFade);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	for (int i=0;i<8;++i) assert(vm.userMarkers.add(i,0,0,0,0));
	assert(!vm.userMarkers.add(1,2,3,4,5));
	puts("  [PASS] HUD flash phases, blip entry, retained target, user marker reuse and cleanup");
}

static void testScriptRadar() {
	using R = scm::ScriptRadar;
	struct RadarHost : scm::Host {
		R r;
		R* scriptRadar() override { return &r; }
		int addBlipForCar(int h) override { return r.add(R::Car, h, 5, 6, 7, 0); }
		int addBlipForCoord(float x, float y, float z, int) override { return r.add(R::Coord, 0, x, y, z, 0); }
		int addBlipForPickup(int h) override { return r.add(R::Pickup, h, 0, 0, 0, 2); }
		int addBlipForChar(int h) override { return r.add(R::Char, h, 1, 2, 3, 0); }
	} host;
	Builder b;
	auto one = [&](int op, int value) { b.op(op); b.pI8(value); };
	auto two = [&](int op, int id, int value) { one(op, id); b.pI8(value); };
	b.op(0x0167); b.pF32(1); b.pF32(2); b.pF32(3); b.pI8(4); b.pI8(3); b.pGlobal(0);
	two(0x0161, 7, 6); b.pI8(1); b.pGlobal(4);
	one(0x03DC, 9); b.pGlobal(8);
	one(0x0187, 100); b.pGlobal(28);
	two(0x07E0, 4, 1); two(0x07E0, 2, 1);
	two(0x07E0, 0, 1); two(0x07E0, 65, 1);
	two(0x0168, 1, 9); two(0x08FB, 1, 2); two(0x08FB, 2, 2);
	one(0x075B, 100); one(0x09AC, 1);
	one(0x0904, 6);
	for (int i = 12; i <= 24; i += 4) b.pGlobal(i);
	one(1, 0);
	two(0x07E0, 4, 0); two(0x0165, 2, 7);
	two(0x018B, 2, 2); one(0x09A6, 1); one(0x09AC, 0); one(0x075B, 0);
	one(1, 0);
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	auto& r = host.r;
	assert(vm.globalInt(0) == 1 && vm.globalInt(4) == 2 && vm.globalInt(8) == 3);
	assert(vm.globalInt(12) == 144 && vm.globalInt(16) == 98 && vm.globalInt(20) == 16 && vm.globalInt(24) == 255);
	assert(r.get(1)->z == 3 && r.get(1)->radius == 9 && r.get(1)->tint().r == scm::hudColour(0).r);
	assert(r.get(2)->handle == 7 && r.get(2)->tint().r == scm::hudColour(3).r && !r.visible(*r.get(2)));
	assert(!r.visible(*r.get(3)) && r.hideFrontend && r.zoom == 100);
	assert(vm.globalInt(28) == 4 && r.get(4)->tint().b == scm::hudColour(2).b);
	assert(r.get(1)->drawRadius() == 9 && r.get(1)->drawRadius(true) == 1);
	r.scale(1, 100000);
	assert(r.get(1)->radius == 65535 && r.get(1)->drawRadius() == 34);
	r.scale(1, -1);
	assert(r.get(1)->drawRadius() == 0 && r.get(1)->radius == 0);
	const auto version = r.version;
	r.scale(1, 0);
	r.scale(0, 3);
	r.scale(65, 4);
	r.setFriendly(4,true);
	r.setFriendly(-1,false);
	assert(r.version == version);
	vm.update(16);
	assert(r.version != version && r.get(4)->tint().r == scm::hudColour(0).r);
	assert(r.get(2)->tint().b == scm::hudColour(2).b);
	r.setColour(4,0x12345678);
	r.setFriendly(4,true);
	const auto custom = r.get(4)->tint();
	assert(custom.r==0x12 && custom.g==0x34 && custom.b==0x56 && custom.a==0x78);
	r.remove(4);
	assert(r.add(R::Car, 12, 1, 2, 3, 0) == 4 && !r.get(4)->friendly);
	assert(r.get(4)->tint().r == scm::hudColour(0).r);
	assert(r.visible(*r.get(2)) && r.visible(*r.get(3)) && !r.hideFrontend && !r.zoom);
	r.detach(R::Pickup, 9);
	assert(!r.get(3) && r.get(2));
	vm.update(16);
	assert(!r.get(1) && !r.allLevels);
	for (int i = 1; i <= R::Capacity; ++i) assert(r.add(R::Coord, 0, 0, 0, 0, 0) == i);
	assert(!r.add(R::Coord, 0, 0, 0, 0, 0));
	r.remove(1);
	assert(r.add(R::Coord, 0, 0, 0, 0, 0) == 1 && r.get(1)->radius == 1);
	assert(!scm::hudColour(-1).a && !scm::hudColour(9999).a);
}

static void testMissionHud() {
	struct MeterHost : MockHost {
		int score = 0, beeps = 0, clears = 0;
		void setIntStat(int, int n) override { score = n; }
		int getIntStat(int) override { return score; }
		void timerBeep() override { ++beeps; }
		void clearScriptBanner() override { ++clears; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto toggle = [&](int op, bool on) { b.op(op); b.pI8(on); };
	auto label = [&](int op, const char* key) { b.op(op); b.pShortStr(key); };
	auto stat = [&](int op) { b.op(op); b.pI8(64); b.pI8(5); };
	b.op(0x03C3); b.pGlobal(0); b.pI8(0); b.pShortStr("TIME");
	b.op(0x0890); b.pGlobal(0); b.pI8(3);
	b.op(0x03C4); b.pGlobal(4); b.pI8(0); b.pShortStr("SCORE");
	b.op(0x04F7); b.pGlobal(8); b.pI8(1); b.pI8(2); b.pShortStr("DAMAGE");
	b.op(0x059C); b.pGlobal(8); b.pI8(1);
	toggle(0x08F8,false); stat(0x0623);
	label(0x0513,"HELP"); b.pI8(7);
	label(0x02FD,"SUB"); b.pI8(4); b.pI8(-5); b.pI16(5000); b.pI8(0);
	label(0x0A2A,"help"); wait();
	toggle(0x0396,true);
	toggle(0x08F8,true); stat(0x0A10);
	b.op(0x08FE); wait();
	b.op(0x014F); b.pGlobal(4); // equal values do not identify the same variable
	b.op(0x0151); b.pGlobal(4);
	b.op(0x03E6); stat(0x0623);
	b.op(0x076F); wait();
	toggle(0x0396,false);
	toggle(0x09EE,true);
	label(0x036D,"BIG"); b.pI8(10); b.pI8(20); b.pI16(4000); b.pI8(2);
	b.op(0x03EB); b.op(0x0A0E); b.pI8(1); wait();
	b.op(0x0A0E); b.pI8(2);
	b.op(0x0151); b.pGlobal(8);
	b.op(0x076F,true); wait();
	b.op(0x014E); b.pGlobal(0); b.pI8(1);
	label(0x0512,"HELP");
	label(0x01E4,"NUM"); b.pI8(-8); b.pI16(1500); b.pI8(0);
	label(0x00BA,"BIG"); b.pI16(2000); b.pI8(1);
	label(0x03D6,"big"); wait();
	b.op(0x014F); b.pGlobal(0);
	b.op(0x03C4); b.pLocal(1); b.pI8(0); b.pShortStr("LOCAL");
	b.op(0x08FE); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0,0,"meters",true);
	vm.setGlobalInt(0,3100); vm.setGlobalInt(4,2900); vm.setGlobalInt(8,67);
	const auto& hud = vm.missionHud();
	auto tick = [&](int dt) {
		vm.update(dt);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
	};
	tick(16);
	assert(vm.thread(tid)->condResult && hud.help.numbers[0]==7 && !hud.statMs);
	assert(hud.counters[2].value()==67 && hud.counters[2].alternate && hud.counters[2].flashMs);
	assert(hud.small.numbers[0]==4 && hud.small.numbers[1]==-5);
	tick(200);
	assert(vm.thread(tid)->condResult && host.beeps==1 && !hud.statMs && host.score==10);
	assert(hud.frozen && vm.globalInt(0)==2900);
	vm.setGlobalInt(8,43);
	tick(1300);
	assert(vm.thread(tid)->condResult && !hud.help.active() && hud.small.active());
	assert(hud.timer.value()==2900 && !hud.counters[0].ref && hud.counters[2].value()==43);
	assert(!hud.counters[2].flashMs && hud.statMs && hud.change==5 && host.score==15);
	tick(16);
	assert(!hud.small.active() && hud.big.active() && hud.force);
	tick(3000);
	assert(!hud.timer.ref && vm.globalInt(0)==0 && !hud.counters[2].ref);
	assert(vm.thread(tid)->condResult && !hud.big.active() && !hud.statMs && host.clears==2);
	tick(16);
	assert(hud.small.numbers[0]==-8 && !hud.big.active());
	tick(2000);
	assert(vm.thread(tid)->condResult && hud.help.active() && !hud.small.active());
	assert(vm.globalInt(0)==2000 && !hud.timer.ref && hud.counters[0].ref);
	tick(16);
	assert(!hud.counters[0].ref);
	vm.stopAllThreads();
	assert(!hud.help.active() && !hud.force && hud.showStats);
	printf("  [PASS] live HUD variables, timers, messages and stat notifications\n");
}

static void testCameraAttachments() {
	struct RigHost : MockHost {
		bool actor = true;
		float angle = 0, x = 10, pitch = 0;
		bool getCarPos(int h, float& a, float& b, float& c) override {
			a = x; b = 20; c = 3;
			return h == 7;
		}
		float getCarHeading(int) override { return angle; }
		bool carPose(int h, scm::ObjectPose& pose) override {
			if (!MockHost::carPose(h, pose)) return false;
			if (pitch) pose.rotate(pitch, 0, angle);
			return true;
		}
		bool getCharPos(int h, float& a, float& b, float& c) override {
			if (h != 100) return MockHost::getCharPos(h, a, b, c);
			a = 5; b = 6; c = 7;
			return actor;
		}
	} host;
	Builder b;
	auto vec = [&](float x, float y, float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto sample = [&] {
		b.op(0x068D); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);
		b.op(0x068E); b.pGlobal(12); b.pGlobal(16); b.pGlobal(20);
		b.op(1); b.pI8(0);
	};
	auto mount = [&](int op, int h, int target, int style=2) {
		b.op(op); b.pI8(h); vec(0,2,1);
		if (op == 0x0679 || op == 0x067C) vec(0,0,90);
		else b.pI8(target);
		b.pF32(12); b.pI8(style);
		sample();
	};
	mount(0x0679,7,0);
	sample();
	mount(0x067B,7,-1); // stale target must leave the current shot intact
	sample();
	mount(0x067A,7,7);
	mount(0x067B,7,100);
	mount(0x067C,100,0);
	mount(0x067D,100,7);
	mount(0x067E,100,1);
	sample();
	b.op(0x015F); vec(40,50,60); vec(0,0,0);
	b.op(0x0158); b.pI8(7); b.pI8(15); b.pI8(2); sample();
	b.op(0x0159); b.pI8(100); b.pI8(4); b.pI8(2); sample();
	b.op(0x0944); b.pI8(100); sample();
	b.op(0x0A25); b.pF32(3); b.pF32(-6); sample();
	mount(0x067B,7,100,1);
	sample(); sample();
	mount(0x067D,100,7);
	mount(0x067D,100,7);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	auto tick = [&](unsigned ms=16) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
	};
	auto near = [&](int off, float v) { return fabsf(vm.globalFloat(off)-v) < .001f; };
	tick();
	assert(near(0,10) && near(4,22) && near(8,4) && near(12,9) && near(16,22));
	assert(vm.camera().mounted.roll == 12);
	host.pitch = 90;
	tick();
	assert(near(0,10) && near(4,19) && near(8,5) && near(12,9));
	tick();
	assert(vm.camera().rig.aim == scm::Parent::None && near(8,5));
	host.pitch = 0;
	host.angle = 90;
	host.x = 11;
	tick();
	assert(near(0,9) && near(4,20) && near(12,9) && near(16,19));
	tick(); assert(near(12,11) && near(16,20) && near(20,3));
	tick(); assert(near(12,5) && near(16,6) && near(20,8));
	tick(); assert(near(0,5) && near(4,8) && near(12,4));
	tick(); assert(near(0,5) && near(12,11));
	tick(); assert(near(0,5) && near(12,0) && near(20,1));
	host.px = 30;
	tick(); assert(near(12,30));
	tick(); assert(near(0,40) && near(4,50) && near(12,11));
	tick(); assert(near(4,2) && near(16,6));
	tick(); assert(near(4,10));
	tick(); assert(near(0,8) && near(4,0));
	tick(); assert(near(0,8) && near(4,0));
	tick(250); assert(near(0,8.5f) && near(4,10));
	tick(250); assert(near(0,9) && near(4,20));
	vm.entityRemoved(scm::Parent::Char, 100);
	assert(!vm.camera().active());
	tick();
	vm.entityRemoved(scm::Parent::Car,7);
	assert(!vm.camera().active());
	tick();
	host.actor = false;
	vm.refreshCamera();
	assert(!vm.camera().active());
	printf("  [PASS] camera mounts, moving targets, transitions and entity removal\n");
}

static void testMissionSceneCommands() {
	struct Host : MockHost {
		scm::ScriptRadar radar;
		scm::ScriptRadar* scriptRadar() override { return &radar; }
		int clears=0;
		void clearAmbient(const scm::FireRegion& r) override {
			assert(r.sphere && r.contains(3,4,0) && !r.contains(4,4,0) && !r.contains(0,0,6));
			++clears;
		}
	} host;
	using Fx=scm::WorldEffects;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto vec=[&](float x,float y,float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	for (int mode : {0,1,2,3}) {
		b.op(0x018B); b.pI8(1); b.pI8(mode);
		if (mode<2) { b.op(0x0395); vec(0,0,0); b.pF32(5); b.pI8(mode); }
		wait();
	}
	for (int i=0;i<2;++i) {
		b.op(0x015F); vec(i*10,0,1); vec(i,0,0);
		b.op(0x0160); vec(i*10,10,1); b.pI8(i ? 1 : 2);
		wait();
	}
	for (auto key:{"DROP","KEEP","DROP"}) {
		b.op(0x00BB); b.pShortStr(key); b.pI16(2000); b.pI8(0);
	}
	b.op(0x03D5); b.pShortStr("drop"); wait();
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	auto& radar=host.radar;
	assert(radar.add(scm::ScriptRadar::Pickup,1,0,0,0,0)==1);
	auto* local=vm.effects.allocate(Fx::Smoke,3,4,0,0);
	auto* far=vm.effects.allocate(Fx::Smoke,4,4,0,0);
	auto* interior=vm.effects.allocate(Fx::Smoke,0,1,0,1);
	local->playing=far->playing=interior->playing=true;
	for (int mode=0;mode<4;++mode) {
		vm.update(16);
		const auto& m=*radar.get(1);
		assert(radar.visible(m)==bool(mode&2) && radar.worldMarker(m,0)==bool(mode&1));
		assert(!radar.worldMarker(m,1) && local->playing==(mode==0) && far->playing && interior->playing);
	}
	assert(host.clears==2 && vm.effects.find(local->handle,false)==local);
	auto sample=[&](int ms) { vm.update(ms); scm::CameraView view{}; vm.camera().apply(view); return view; };
	auto first=sample(16);
	auto transition=sample(16);
	assert(first.eye[0]==0 && transition.eye[0]==0);
	auto middle=sample(250);
	assert(fabsf(middle.eye[0]-5)<.01f && fabsf(middle.roll-22.5f)<.01f);
	auto end=sample(250);
	assert(end.eye[0]==10 && fabsf(end.roll-45)<.01f);
	assert(!strcmp(vm.missionHud().small.key,"KEEP") && !vm.missionHud().subtitles.count);
	puts("  [PASS] scene radius, particle isolation, pickup display, fixed camera blend and queued prints");
}

static void testMissionSlotOwnership() {
	struct Host : MockHost {
		int refs=0, plays=0;
		bool active[5]{};
		bool scriptAudioAvailable() override { return true; }
		bool retainMissionSample(int slot,int bank,int id) override {
			assert(slot>=1 && slot<=2 && bank==147 && id==1);
			++refs; return true;
		}
		void releaseMissionSample(int slot) override { assert(!active[slot]); --refs; }
		bool playVoice(int slot,int,int,const float*) override { ++plays; active[slot]=true; return true; }
		bool voicePlaying(int slot) override { return active[slot]; }
		void stopVoice(int slot) override { active[slot]=false; }
	} host;
	Builder b;
	auto cmd=[&](int op,int slot) { b.op(op); b.pI8(slot); };
	for (int slot:{1,2}) { cmd(0x03CF,slot); b.pI16(2001); }
	cmd(0x03D0,1); cmd(1,0);
	cmd(0x03D1,1); cmd(0x03D1,1); cmd(0x03D1,2); cmd(1,0);
	cmd(0x040D,1); cmd(0x03D0,1); cmd(1,0);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	vm.update(16); assert(vm.thread(tid)->condResult && host.refs==2);
	vm.update(16); assert(host.plays==2 && host.refs==2);
	vm.update(16); assert(!vm.thread(tid)->condResult && !host.active[1] && host.active[2] && host.refs==1);
	vm.stopAllThreads();
	assert(!host.refs && !host.active[2]);
	puts("  [PASS] mission audio shared sample ownership, duplicate play and clear");
}

static void testReportedEventsAndSpeech() {
	struct Host : MockHost {
		bool active[7]{};
		int bank[7]{}, sample[7]{}, plays=0, music=0;
		float x[7]{};
		bool doesCharExist(int a) override { return a==1 || a==100; }
		bool isCharDead(int a) override { return !doesCharExist(a); }
		bool getCharPos(int,float& a,float& b,float& c) override { a=7; b=c=0; return true; }
		int speechModel(int) override { return 28; }
		bool scriptAudioAvailable() override { return true; }
		bool sampleReady(int,int) override { return true; }
		void missionAmbience(int id) override { music=id; }
		bool playVoice(int i,int b,int s,const float* pos) override {
			assert(i==5 || i==6);
			bank[i]=b; sample[i]=s; x[i]=pos ? pos[0] : -1;
			++plays;
			return active[i]=true;
		}
		bool voicePlaying(int i) override { return active[i]; }
		void stopVoice(int i) override { active[i]=false; }
	} host;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto mute=[&](int on){ b.op(0x0A09); b.pI8(100); b.pI8(on); };
	auto ambient=[&](int off){ b.op(0x0947); b.pI8(100); b.pI8(75); b.pGlobal(off); };
	auto event=[&](int id,int x){ b.op(0x097A); b.pF32(x); b.pF32(0); b.pF32(0); b.pI16(id); };
	ambient(0); wait();
	mute(1); ambient(4);
	b.op(0x09D5); b.pI8(100); b.pI8(75); b.pI8(1); b.pI8(1); b.pI8(1); b.pGlobal(8); wait();
	b.op(0x09D6); b.pI8(100); b.pI16(2203); b.pI8(0); b.pI8(0); b.pI8(0);
	mute(1); wait();
	mute(0); ambient(12); wait();
	event(1161,21); event(1161,21); event(1058,99); event(1185,0); wait();
	event(1162,21); event(1064,0); event(1186,0); wait();
	event(1035,3); wait();
	event(1036,3); wait();
	mute(1); wait();
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	auto tick=[&]{ vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick(); assert(host.active[5] && vm.globalInt(0)==55);
	tick(); assert(!host.active[5] && vm.ambientSpeechMuted(100) && !vm.ambientSpeechMuted(1));
	assert(vm.globalInt(4)==-1 && vm.globalInt(8)==-1);
	tick(); assert(host.active[5] && host.bank[5]==148 && host.sample[5]==3);
	host.active[5]=false;
	tick(); assert(vm.globalInt(12)==55 && !vm.ambientSpeechMuted(100));
	host.active[5]=false;
	tick(); assert(host.plays==5 && host.music==142 && host.bank[5]==351 && host.x[5]==21);
	assert(host.bank[6]==59 && host.sample[6]==18 && host.x[6]==-1);
	tick(); assert(host.music==-142 && host.bank[5]==222 && host.sample[5]==6 && host.x[5]==-1);
	host.active[5]=false;
	tick(); assert(host.bank[5]==51 && host.sample[5]==0 && host.x[5]==3);
	tick(); assert(host.bank[5]==51 && host.sample[5]==2 && host.x[5]==3);
	tick(); assert(vm.ambientSpeechMuted(100));
	vm.entityRemoved(scm::Parent::Char,100);
	assert(!vm.ambientSpeechMuted(100));
	puts("  [PASS] speech reservation, scripted lines, positional loops, frontend cues and ambience");
}

static void testMissionBankEvents() {
	struct Host : MockHost {
		bool ready=false,playing=false;
		int held=0, released=0;
		bool scriptAudioAvailable() override { return true; }
		bool retainMissionBank(int slot,int bank) override {
			assert(bank==226 && (slot==3 || slot==4));
			held|=1<<slot;
			return ready;
		}
		void releaseMissionBank(int slot) override {
			assert(held&(1<<slot));
			held&=~(1<<slot);
			++released;
		}
		bool sampleReady(int bank,int sample) override { return bank==226 && sample==2; }
		bool playVoice(int slot,int bank,int sample,const float*) override {
			assert(slot==5 && bank==226 && sample==2);
			playing=true;
			return true;
		}
		bool voicePlaying(int slot) override { return slot==5 && playing; }
		void stopVoice(int slot) override { assert(slot==5); playing=false; }
	} host;
	for (int i=1800;i<=1829;++i) assert(scm::VoiceClip::mission(i).whole());
	assert(!scm::VoiceClip::mission(1830).bank && !scm::VoiceClip::mission(2001).whole());
	Builder b;
	auto cmd=[&](int op,int slot) { b.op(op); b.pI8(slot); };
	auto wait=[&] { cmd(1,0); };
	for (int slot:{3,4}) { cmd(0x03CF,slot); b.pI16(1820); }
	cmd(0x03D0,3); wait();
	cmd(0x03D0,3); cmd(0x03D1,3); wait();
	b.op(0x097A); for(int i=0;i<3;++i) b.pF32(0); b.pI16(1115);
	cmd(0x03D2,3); wait();
	cmd(0x040D,3); cmd(0x03D0,4); wait();
	cmd(0x03CF,4); b.pI16(1820); wait();
	cmd(0x03D0,4); wait();
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	int tid=vm.startThread(0);
	auto tick=[&](int ms=16) { vm.update(ms); return vm.thread(tid)->condResult; };
	assert(!tick() && host.held==24);
	host.ready=true;
	assert(tick() && !host.playing);
	assert(!tick() && host.playing);
	assert(tick() && !host.playing && host.held==16);
	host.ready=false;
	tick();
	assert(tick(2000) && !host.held && host.released==3);
	puts("  [PASS] mission banks, shared ownership, linked one-shots and partial-load timeout");
}

static void testSpecialProfilesAndStages() {
	struct Host : MockHost {
		int decision=-2;
		bool doesCharExist(int actor) override { return actor==100; }
		bool isCharDead(int actor) override { return actor!=100; }
		bool getCharPos(int actor,float& x,float& y,float& z) override {
			x=y=z=0;
			return actor==100;
		}
		void setCharReaction(int actor,int id,scm::Reaction) override {
			assert(actor==100); decision=id;
		}
		float animationCommand(int,int,const char*,float task) override { return task==0x0A1A ? 1 : 7; }
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto status=[&](int task,int offset) { b.op(0x062E); b.pI8(100); b.pI16(task); b.pGlobal(offset); };
	b.op(0x07E5); b.pI32(65543); b.pGlobal(0);
	b.op(0x060B); b.pI8(100); b.pGlobal(0);
	b.op(0x060A); b.pI8(4); b.pGlobal(4);
	b.op(0x05BA); b.pI8(100); b.pI8(32);
	status(-1,8); wait();
	status(0x05BA,12); wait();
	status(0x05BA,16); status(0x0A1A,20);
	b.op(0x060B); b.pI8(100); b.pI8(-1);
	b.op(0x061D); for (int i=0;i<5;++i) b.pF32(0); b.pI8(0); b.pGlobal(24);
	b.op(0x074C); b.pI8(100); b.pGlobal(24);
	status(0x074C,28); wait();
	status(0x074C,32); wait();
	b.op(0x05B9); b.pI8(100); b.pI8(-1); status(0x05B9,36); wait();
	status(0x05B9,40); wait();
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	using R=scm::Reaction;
	assert(host.decision>0 && host.decision==vm.globalInt(0));
	assert(vm.pedEventTask(host.decision,R::Normal,31,0,false,49)==413);
	assert(vm.pedEventTask(host.decision,R::Normal,31,0,false,50)==427);
	assert(vm.pedEventTask(vm.globalInt(4),R::Normal,9,2,false,0)==1028);
	assert(vm.pedEventTask(65536,R::Tough,15,1,false,0)==1200);
	assert(vm.pedEventTask(65537,R::Tough,31,3,false,0)==1105);
	assert(vm.pedEventTask(65541,R::Normal,12,2,false,0)==412);
	assert(vm.globalInt(8)==1);
	vm.update(16); assert(vm.globalInt(12)==1 && vm.standingStill(100));
	vm.update(16); assert(!vm.standingStill(100) && vm.globalInt(16)==7 && vm.globalInt(20)==6 && !host.decision);
	vm.update(16); assert(vm.globalInt(28)==1 && vm.globalInt(32)==5);
	vm.update(16); assert(vm.globalInt(36)==1);
	vm.entityRemoved(scm::Parent::Char,100);
	vm.update(16); assert(vm.globalInt(40)==7);
	puts("  [PASS] specialised profiles, reset, timed, wildcard, secondary and attractor task status");
}

static void testDeferredSequence() {
	struct Host : MockHost {
		bool blocked=true;
		int playing=0;
		bool doesCharExist(int h) override { return h==100; }
		bool isCharDead(int h) override { return h!=100; }
		bool deferAnimation(int,const scm::Animation&) override { return blocked; }
		bool animationBlocked(int) override { return blocked && seen; }
		bool seen=false;
		void playAnimation(int,const scm::Animation& a) override { playing=a.task; }
		float animationCommand(int,int,const char*,float op) override { return playing==op ? 1 : 7; }
	} host;
	using R=scm::Reaction;
	scm::Vm vm;
	assert(vm.pedEventTask(65542,R::Passive,15,1,false,10)==200);
	assert(vm.pedEventTask(65540,R::Weak,9,1,false,49)==911);
	assert(vm.pedEventTask(65540,R::Weak,9,1,true,50)==726);
	assert(vm.pedEventTask(65539,R::Tough,9,1,false,50)==1000);
	scm::Combat c{};
	assert(c.hitChance(.4f)==.4f);
	c.accuracy=scm::Combat::percent(0); assert(!c.hitChance(.5f));
	c.accuracy=scm::Combat::percent(100); assert(c.hitChance(.7f)==1.f);
	Builder b;
	b.op(0x0615); b.pGlobal(0);
	for (int op : {0x0605,0x0812}) {
		b.op(op); b.pI8(-1); b.pShortStr("IDLE_chat"); b.pShortStr("ped");
		b.pF32(4); for (int i:{0,1,1,0,-1}) b.pI8(i);
	}
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	b.op(0x061B); b.pGlobal(0);
	for (int i=0;i<6;++i) {
		b.op(0x062E); b.pI8(100); b.pI16(0x0618); b.pGlobal(4);
		b.op(0x062E); b.pI8(100); b.pI16(i<3 ? 0x0605 : 0x0812); b.pGlobal(8);
		b.op(1); b.pI8(0);
	}
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	for (int i=0;i<6;++i) {
		host.blocked=i<2 || i==3;
		host.seen=i>=3;
		if (i==3 || i==5) host.playing=0;
		vm.update(16);
		assert(host.playing==(i==2 ? 0x0605 : i==4 ? 0x0812 : 0));
		constexpr int clipStatus[]={0,0,1,2,1,7};
		assert(vm.globalInt(4)==(i==5 ? 7 : 1) && vm.globalInt(8)==clipStatus[i]);
	}
	puts("  [PASS] decision profiles, accuracy limits and deferred sequence animation status");
}

static void testCameraChannels() {
	struct CameraHost : MockHost {
		scm::CameraView gameCamera() override { return {{0,-10,0},{0,0,0},70}; }
		void clipCamera(scm::CameraView& v) const override { v.shorten(.5f); }
	} host;
	Builder b;
	auto vec=[&](float x,float y,float z){b.pF32(x); b.pF32(y); b.pF32(z);};
	auto wait=[&]{b.op(1); b.pI8(0);};
	auto query=[&]{b.op(0x068D); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);};
	b.op(0x09EC); b.pI8(1);
	b.op(0x0936); vec(0,-10,0); vec(0,-30,0); b.pI16(1000); b.pI8(0);
	b.op(0x0920); vec(0,0,0); vec(0,10,0); b.pI16(500); b.pI8(1);
	b.op(0x0922); b.pF32(120); b.pF32(8); b.pI16(1000); b.pI8(1);
	query(); wait();
	b.op(0x09EC); b.pI8(0);
	b.op(0x0936); vec(NAN,0,0); vec(0,0,0); b.pI8(0); b.pI8(0);
	b.op(0x0920); vec(0,0,0); vec(0,INFINITY,0); b.pI8(0); b.pI8(0);
	b.op(0x0922); b.pF32(40); b.pF32(NAN); b.pI8(0); b.pI8(0);
	query(); wait();
	b.op(0x099C); b.pI8(3); b.pF32(90000); b.pF32(1); wait();
	b.op(0x099C); b.pI8(0); b.pF32(0); b.pF32(0); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int id=vm.startThread(0);
	vm.update(16);
	assert(fabsf(vm.globalFloat(4)+4.85f)<.001f);
	vm.update(250);
	assert(vm.globalFloat(4)==-15);
	scm::CameraView view{};
	vm.camera().apply(view);
	assert(view.target[1]==5 && view.fov==102.5f);
	vm.update(250);
	assert(vm.presentation().shakeMs==90000 && !vm.camera().track.running());
	vm.update(1000);
	assert(!vm.presentation().shakeMs && !vm.thread(id)->faulted);
	vm.camera().apply(view);
	assert(view.eye[1]==-30 && view.fov==8);
	// Starting a zoom must leave a concurrent smooth point transition intact.
	scm::ScriptCamera cam{};
	cam.beginBlend(host.gameCamera());
	cam.zoom.from[0]=90; cam.zoom.to[0]=70; cam.zoom.start(500,false);
	cam.tick(125);
	view={};
	cam.apply(view);
	assert(view.eye[1]==-7.5f && view.fov==85);
	for (unsigned mode=0;mode<4;++mode) {
		float a=0,b=0,c=0;
		scm::cameraShake(mode,137,500,2,a,b,c);
		assert(isfinite(a+b+c) && a!=0 && b!=0);
		scm::cameraShake(mode,137,500,2,a,b,c);
		float x=0,y=0,z=0;
		scm::cameraShake(mode,137,500,4,x,y,z);
		assert(a==x && b==y && c==z);
		scm::cameraShake(mode,500,500,2,x,y,z);
		assert(a==x && b==y && c==z);
	}
}

static void testCameraCommands() {
	struct CameraHost : MockHost {
		int facing = 0;
		void faceCamera(bool front) override { facing = front ? 1 : -1; }
		scm::CameraView gameCamera() override { return {{2,-6,4}, {2,0,1}, 70}; }
	} host;
	Builder b;
	auto vec = [&](float x, float y, float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto query = [&] {
		b.op(0x068D); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);
		b.op(0x068E); b.pGlobal(12); b.pGlobal(16); b.pGlobal(20);
		b.op(0x0801); b.pGlobal(24);
	};
	b.op(0x015F); vec(5,6,7); vec(0,0,0);
	b.op(0x0160); vec(9,10,11); b.pI8(2);
	b.op(0x0925);
	for (int op : {0x092F,0x0930,0x0931}) { b.op(op); b.pI8(1); }
	b.op(0x0936); vec(0,0,1); vec(16,8,5); b.pI16(1000); b.pI8(1);
	b.op(0x0920); vec(2,3,4); vec(4,7,8); b.pI16(500); b.pI8(0);
	b.op(0x0922); b.pF32(80); b.pF32(40); b.pI16(1000); b.pI8(0);
	query(); b.op(0x0933); wait();
	query(); b.op(0x0934); wait();
	query(); b.op(0x0934, true); wait();
	query(); b.op(0x0933, true); wait();
	query(); wait();
	b.op(0x0925); query(); wait();
	b.op(0x015A); wait(); query(); wait(); query(); wait();
	b.op(0x0922); b.pF32(85); b.pF32(55); b.pI8(0); b.pI8(0); query(); wait();
	query(); wait();
	b.op(0x0160); vec(4,3,2); b.pI8(2);
	b.op(0x02EB); query(); wait();
	b.op(0x03C8); wait(); b.op(0x0373); wait();
	b.op(0x0160); vec(1,2,3); b.pI8(2);
	b.op(0x00D8); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	auto tick = [&](unsigned ms) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
	};
	tick(16);
	assert(vm.thread(tid)->condResult && vm.globalFloat(0)==0 && vm.globalFloat(24)==80);
	tick(250);
	assert(vm.thread(tid)->condResult && vm.globalFloat(0)==2.5f && vm.globalFloat(12)==3 && vm.globalFloat(24)==70);
	tick(250);
	assert(vm.thread(tid)->condResult && vm.globalFloat(0)==8 && vm.globalFloat(12)==4);
	tick(700);
	assert(vm.thread(tid)->condResult && vm.globalFloat(0)==16 && vm.globalFloat(24)==40);
	tick(100);
	assert(vm.globalFloat(8)==5 && vm.globalFloat(16)==7 && vm.globalFloat(24)==40);
	tick(16);
	assert(vm.globalFloat(0)==5 && vm.globalFloat(12)==9 && vm.globalFloat(24)==70);
	tick(16); tick(250);
	assert(vm.globalFloat(0)==3.5f && vm.globalFloat(12)==5.5f);
	tick(250);
	assert(!vm.camera().active() && vm.globalFloat(0)==2);
	tick(16);
	assert(vm.globalFloat(24)==55);
	tick(16);
	assert(vm.globalFloat(24)==70 && !vm.camera().active());
	tick(16);
	assert(!vm.camera().active() && vm.globalFloat(12)==2);
	tick(16); assert(host.facing==1);
	tick(16); assert(host.facing==-1);
	tick(16); assert(!vm.camera().active());
}

static void testNpcMovementCommands() {
	struct MovementHost : MockHost {
		int active=0, calls=0;
		bool flat=false, exiting=false;
		float range=0;
		bool doesCharExist(int a) override { return a==100 || a==1; }
		bool isCharDead(int a) override { return !doesCharExist(a); }
		void actorPolicy(int a,int op,bool on) override { assert(a==100 && op==0x09F4); flat=on; }
		void followRange(int a,float r) override { assert(a==100); range=r; }
		void taskApproach(int a,int op,int target,int ms,float radius) override {
			assert(a==100 && target==(op==0x0772 ? 7 : 1));
			if (op==0x0850 || op==0x0859) assert(ms==-1 && radius>0);
			else assert(ms==500 && radius==2);
			active=op; ++calls;
		}
		void taskEscape(int a,int op,int threat,float x,float y,float z,float r,int ms,float car,bool shoot,int burst,int cooldown) override {
			assert(a==100 && r==20 && ms==900);
			if (op==0x05DA || op==0x05DC) assert(!threat && x==2 && y==3 && z==4);
			else assert(threat==1);
			assert(car==(op==0x0751 ? 12 : 0));
			assert(shoot==(op==0x0751) && burst==(shoot ? 200 : 0) && cooldown==(shoot ? 400 : 0));
			active=op; ++calls;
		}
		int carUsing(int a) override { return a==100 ? 7 : 0; }
		void taskLeaveCar(int a,int car) override {
			assert(a==100 && car==7);
			exiting=true; active=0; ++calls;
		}
		bool passengerBusy(int a) override { return a==100 && exiting; }
		void taskPathRadius(int a,float x,float y,float z,int mode,int ms,float radius) override {
			assert(a==100 && x==2 && y==3 && z==4 && mode==6 && ms==500 && radius==2.5f);
			assert(!exiting && flat && range==18);
			active=0x0A2E; ++calls;
		}
		bool walkActive(int a,int op) override { return a==100 && active==op; }
		void taskClear(int) override { active=0; }
	} host;
	Builder b;
	auto vec=[&]{ b.pF32(2); b.pF32(3); b.pF32(4); };
	auto status=[&](int op,int out){ b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(out); };
	auto wait=[&]{ b.op(1); b.pI8(0); };
	b.op(0x0648); b.pI8(100); b.pF32(18);
	b.op(0x09F4); b.pI8(100); b.pI8(1);
	int off=4;
	for (int op:{0x05D9,0x0772,0x0850,0x0859,0x05DA,0x05DC,0x05DB,0x0751}) {
		b.op(op); b.pI8(100);
		if (op==0x05DA || op==0x05DC) vec();
		else b.pI8(op==0x0772 ? 7 : 1);
		if (op==0x05D9 || op==0x0772) { b.pI16(500); b.pF32(2); }
		else if (op!=0x0850 && op!=0x0859) {
			b.pF32(20); b.pI16(900);
			if (op==0x0751) { b.pI8(1); b.pI16(200); b.pI16(400); b.pF32(12); }
		}
		status(op,off); off+=4;
	}
	b.op(0x0615); b.pGlobal(0);
	b.op(0x0633); b.pI8(-1);
	b.op(0x0A2E); b.pI8(-1); vec(); b.pI8(6); b.pI16(500); b.pF32(2.5f);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	b.op(0x061B); b.pGlobal(0);
	status(0x0633,36); wait(); wait();
	status(0x0A2E,40); status(0x0618,44); wait();
	b.op(0x0687); b.pI8(100);
	status(0x0A2E,48); status(0x0618,52);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16); vm.update(16);
	assert(host.calls==9 && host.exiting);
	host.exiting=false;
	vm.update(16);
	assert(host.calls==10 && host.active==0x0A2E);
	for (int i=4;i<=44;i+=4) assert(vm.globalInt(i)==1);
	vm.update(16);
	assert(vm.globalInt(48)==7 && vm.globalInt(52)==7 && !host.active);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] NPC approach, pursuit, escape, exit sequence and path policies");
}

static void testRoadRoutes() {
	struct RouteHost : MockHost {
		std::vector<int> goals[5];
		int style=-1,clips=0,deckOffset=0;
		bool busy=false;
		bool doesCharExist(int a) override { return a>=100 && a<=104; }
		bool isCharDead(int a) override { return !doesCharExist(a); }
		bool isCarDead(int h) override { return h!=7 && h!=8 && h!=9; }
		int driverOf(int h) override { return h==9 ? 0 : h+94; }
		bool closestRoad(float x,float y,float z,int rank,float* out) override {
			assert(x==10 && y==2 && z==3);
			out[0]=rank; out[1]=y; out[2]=z; out[3]=270;
			return true;
		}
		bool getCharPos(int a,float& x,float& y,float& z) override {
			if (!doesCharExist(a) || goals[a-100].empty()) return false;
			x=goals[a-100].back(); y=2; z=3; return true;
		}
		bool getCarPos(int h,float& x,float& y,float& z) override {
			if (!getCharPos(driverOf(h),x,y,z)) return false;
			if (h==7) z+=deckOffset;
			return true;
		}
		void taskWalk(int a,float x,float,float,int move,int,int) override {
			assert(move==4);
			goals[a-100].push_back(int(x));
		}
		void setDrivingStyle(int h,int s) override { assert(h==8); style=s; }
		void driveTo(int a,int h,float x,float y,float z,float speed,scm::DriveMode mode,int model,int s) override {
			assert(mode==scm::DriveMode::Accurate && model==400 && s==3);
			scm::Host::driveTo(a,h,x,y,z,speed,mode,model,s);
		}
		void taskDrive(int a,int h,float x,float,float,float speed) override {
			assert(a==h+94 && speed==6);
			goals[a-100].push_back(int(x));
		}
		void playAnimation(int a,const scm::Animation& clip) override {
			assert(a==100 && !strcmp(clip.name,"WAVE") && !strcmp(clip.block,"PED"));
			++clips;
		}
		bool walkingToGoal(int a) override { return a==104 && busy; }
		void taskClear(int a) override { if (a==104) busy=false; }
	} host;
	Builder b;
	auto point=[&](int x){ b.pF32(x); b.pF32(2); b.pF32(3); };
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto status=[&](int a,int op,int off) { b.op(0x062E); b.pI8(a); b.pI16(op); b.pGlobal(off); };
	int off=0;
	for (int op:{0x02C1,0x03D3,0x04D3,0x06F8}) {
		b.op(op); point(10);
		if (op==0x04D3 || op==0x06F8) b.pI8(3);
		for (int j=0;j<((op==0x03D3 || op==0x06F8) ? 4 : 3);++j) {
			b.pGlobal(off); off+=4;
		}
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0008); b.pGlobal(80); b.pI8(1);
		b.patchI32(skip,b.pos());
	}
	b.op(0x05D6);
	for (int x:{10,20}) { b.op(0x05D7); point(x); }
	b.op(0x0615); b.pGlobal(60);
	b.op(0x05D8); b.pI8(-1); b.pI8(4); b.pI8(1);
	b.op(0x0616); b.pGlobal(60);
	b.op(0x05D7); point(30);
	b.op(0x06BB); b.pI8(101); b.pI8(7); b.pF32(6);
	b.op(0x07E7); b.pI8(102); b.pI8(8); b.pF32(6); b.pI8(1); b.pI16(400); b.pI8(3);
	b.op(0x06BB); b.pI8(103); b.pI8(9); b.pF32(6);
	b.op(0x05D6);
	b.op(0x0618); b.pI8(100); b.pGlobal(60);
	b.op(0x061B); b.pGlobal(60);
	status(100,0x05D8,64); wait();
	status(103,0x06BB,68); wait(); wait();
	status(100,0x05D8,72);
	b.op(0x0754);
	for (int x:{40,50}) {
		b.op(0x0755); point(x); b.pShortStr(x==40 ? "WAVE" : "NULL"); b.pShortStr("PED");
	}
	for (int a:{100,104}) { b.op(0x0817); b.pI8(a); b.pI8(4); b.pI8(3); }
	b.op(0x0754); wait();
	b.op(0x0687); b.pI8(104);
	wait(); wait();
	b.op(0x0792); b.pI8(100);
	status(100,0x0817,76);
	wait();
	b.op(0x05D6);
	for (int i=0; i<9; ++i) { b.op(0x05D7); point(60+i); }
	b.op(0x05D8); b.pI8(100); b.pI8(4); b.pI8(0);
	b.op(0x05D6);
	for (int i=0;i<9;++i) wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	for (int i=0;i<4;++i) vm.update(16);
	assert(vm.globalInt(80)==4);
	assert(vm.globalFloat(0)==1 && vm.globalFloat(24)==270 && vm.globalFloat(28)==3);
	assert(vm.globalFloat(40)==3 && vm.globalFloat(52)==270);
	assert(vm.globalInt(64)==1 && vm.globalInt(68)==7 && vm.globalInt(72)==7);
	assert(host.goals[0]==std::vector<int>({10,20,10,40}));
	assert(host.goals[1]==std::vector<int>({10,20,30}) && host.goals[2]==host.goals[1]);
	assert(host.style==3 && host.goals[3].size()==1);
	host.busy=true;
	for (int i=0;i<3;++i) vm.update(16);
	assert(!host.busy && host.goals[4].size()==1 && host.clips==1);
	assert(host.goals[0]==std::vector<int>({10,20,10,40,50,40}) && vm.globalInt(76)==7);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	host.goals[0].clear();
	for (int i=0;i<9;++i) vm.update(16);
	assert(host.goals[0]==std::vector<int>({60,61,62,63,64,65,66,67}));
	RouteHost bridge;
	bridge.deckOffset=10;
	scm::Vm replay;
	replay.setHost(&bridge);
	assert(replay.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(replay.startThread(0)>=0);
	for (int i=0;i<4;++i) replay.update(16);
	assert(bridge.goals[1].size()==1 && bridge.goals[2].size()==3);
	puts("  [PASS] Road queries, route snapshots, patrols, driver loss, bridge height and cancellation");
}

static void testVehiclePhysicsCommands() {
	struct PhysicsHost : MockHost {
		scm::ObjectPose p{};
		float turn[3]{};
		bool heavy=false,collision=true;
		bool carPose(int h,scm::ObjectPose& out) override {
			if (h!=7) return false;
			out=p;
			return true;
		}
		void setCarOrientation(int h,const scm::ObjectPose& value) override { assert(h==7); p=value; }
		void setCarExact(int h,float x,float y,float z) override {
			assert(h==7); p.pos[0]=x; p.pos[1]=y; p.pos[2]=z;
		}
		void setCarTurn(int h,const float* w,bool add) override {
			assert(h==7);
			for (int j=0;j<3;++j) turn[j]=(add ? turn[j] : 0)+w[j];
		}
		void setCarHeavy(int h,bool on) override { assert(h==7); heavy=on; }
		void setCarCollision(int h,bool on) override { assert(h==7); collision=on; }
		float carMass(int h) override { return h==7 ? 1500 : 0; }
	} host;
	host.p.rotate(0,0,90);
	Builder b;
	auto cmd=[&](int op) { b.op(op); b.pI8(7); };
	auto vec=[&](float x,float y,float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	cmd(0x01EC); b.pI8(1);
	cmd(0x099A); b.pI8(0);
	cmd(0x06A3); b.pGlobal(0);
	cmd(0x088C); vec(100,-50,6.5f);
	cmd(0x07DB); vec(4,0,0);
	cmd(0x07DB); vec(2,0,0);
	cmd(0x07DA); vec(0,1,0);
	cmd(0x07C6); vec(1,0,0); b.pF32(2);
	cmd(0x0731); b.pF32(-45);
	cmd(0x06BE); b.pGlobal(4);
	cmd(0x077D); b.pGlobal(8);
	cmd(0x083F); b.pGlobal(12);
	cmd(0x07C5); for (int i=0;i<4;++i) b.pGlobal(16+4*i);
	cmd(0x0731); b.pF32(0);
	cmd(0x07C6); for (int i=0;i<4;++i) b.pGlobal(16+4*i);
	cmd(0x07C6); vec(0,0,0); b.pF32(0);
	b.op(0x07C5); b.pI8(99); for (int i=0;i<4;++i) b.pGlobal(32+4*i);
	b.op(1); b.pI8(0);
	cmd(0x07C6); vec(1,0,0); b.pF32(1);
	cmd(0x0731); b.pF32(390);
	cmd(0x0731); b.pF32(30);
	cmd(0x06BE); b.pGlobal(48);
	cmd(0x077D); b.pGlobal(52);
	cmd(0x020D); b.op(1); b.pI8(0);
	cmd(0x07C6); vec(0,0,0); b.pF32(1);
	cmd(0x0731); b.pF32(-25);
	cmd(0x020D); b.op(1); b.pI8(0);
	cmd(0x01EC); b.pI8(0);
	cmd(0x099A); b.pI8(1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(host.heavy && !host.collision && vm.globalFloat(0)==1500);
	assert(host.p.pos[0]==100 && host.p.pos[1]==-50 && host.p.pos[2]==6.5f);
	auto near=[](float x,float y){return fabsf(x-y)<.001f;};
	assert(near(host.turn[0],-1) && near(host.turn[1],2) && near(host.turn[2],0));
	assert(near(vm.globalFloat(4),-45) && near(vm.globalFloat(8),53.1301f));
	assert(near(vm.globalFloat(12),.424264f) && near(host.p.basis[2][2],vm.globalFloat(12)));
	assert(near(host.p.basis[1][2],.8f) && near(host.p.basis[0][2],.424264f));
	assert(vm.globalFloat(32)==0 && vm.globalFloat(44)==1);
	vm.update(16);
	assert(!vm.thread(0)->condResult && near(vm.globalFloat(48),30) && near(vm.globalFloat(52),90));
	vm.update(16);
	assert(vm.thread(0)->condResult);
	vm.update(16);
	assert(!host.heavy && host.collision);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] Vehicle physics, local spin, pitch, roll and quaternion round trip");
}

static void testCreditsAndWorldPresentation() {
	using Credits=scm::Credits;
	using Puff=scm::WorldEffects::Puff;
	static_assert(Credits::rows()==561);
	assert(Credits::key(0)==0 && Credits::key(Credits::rows()-1)==716);
	assert(Credits::key(Credits::rows())==-1);
	struct VisualHost : scm::Host {
		int samples=0;
		float getGroundZ(float x,float y,float z) override {
			assert(x==1 && y==2 && z==3);
			++samples;
			return 1;
		}
		int objectArea() const override { return 4; }
	} host;
	Builder b;
	auto toggle=[&](int op,int handle,int on) { b.op(op); b.pI8(handle); b.pI8(on); };
	auto finished=[&](int off,bool neg=false) {
		b.op(0x0436,neg); b.op(0x004D); auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(off); b.pI8(1); b.patchI32(skip,b.pos());
	};
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto spray=[&] {
		b.op(0x09B8);
		for (int v:{1,2,3,4,0,1}) b.pF32(v);
		b.pI8(10); b.pI8(1);
	};
	finished(0); b.op(0x0434); finished(4,true);
	toggle(0x0418,1,1); toggle(0x0654,1,1); toggle(0x09D7,0,1);
	toggle(0x04F9,15,1); b.op(0x0971); spray(); wait();
	spray(); toggle(0x04F9,16,0); wait();
	b.op(0x0435); finished(8);
	b.op(0x04FA); b.pI8(1); wait();
	b.op(0x0434); toggle(0x0418,1,0); toggle(0x0654,1,0); toggle(0x09D7,1,0); wait();
	finished(12); toggle(0x04F9,0,0); wait();
	b.op(0x04FA); b.pI8(0);
	b.op(0x02CE); b.pF32(1); b.pF32(2); b.pF32(3); b.pGlobal(16);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	auto& o=host.objects.slots[0];
	o.used=true;
	const auto& fx=vm.rules().presentation;
	const bool previous=particles::enabled;
	particles::enabled=false;
	vm.update(16);
	assert(vm.globalInt(0) && vm.globalInt(4) && fx.credits.running);
	assert(o.drawLast && o.scorched && fx.interiorLight && !host.samples && !vm.effects.puffs[0].life);
	particles::enabled=true;
	vm.update(500);
	assert(fx.extraColour.index==15 && fx.extraColour.weight==500);
	const auto& spray0=vm.effects.puffs[0];
	const auto& mark=vm.effects.puffs[3];
	assert(host.samples==1 && spray0.type==Puff::Spray && spray0.area==4 && spray0.velocity[0]==4);
	assert(mark.type==Puff::Stain && fabsf(mark.sprite.z-1.03f)<.001f && !vm.effects.puffs[4].life);
	vm.update(100);
	assert(!fx.credits.running && vm.globalInt(8) && fx.extraColour.weight==600);
	assert(fabsf(spray0.sprite.x-1.4f)<.001f && spray0.velocity[2]<1);
	vm.update(600);
	assert(!fx.extraColour.weight && !o.scorched && !o.drawLast && !fx.interiorLight);
	assert(fx.credits.running && !fx.credits.elapsed && !spray0.life && mark.life);
	vm.update((Credits::height+Credits::rows()*Credits::spacing)*Credits::pixelMs);
	assert(vm.globalInt(12) && !fx.credits.running && !mark.life && fx.extraColour.weight==1000);
	vm.update(16);
	assert(host.samples==2 && vm.globalFloat(16)==1);
	assert(!fx.extraColour.weight && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	particles::enabled=previous;
	printf("  [PASS] Credits, extra colours, object flags, interior light, water and particle settings\n");
}

static void testParticleCommands() {
	struct FXHost : MockHost {
		float radius=0;
		void drawLocation(float,float,float,float r) override { radius=r; }
		bool carPose(int h,scm::ObjectPose& p) override {
			p={}; p.pos[0]=10; p.rotate(0,0,90);
			return h==7;
		}
	} host;
	Builder b;
	auto vec=[&](float x,float y,float z){ b.pF32(x); b.pF32(y); b.pF32(z); };
	auto smoke=[&]{ b.op(0x095C); vec(1,2,3); vec(2,0,0); vec(1,.5f,0); vec(1,2,1); };
	for (int i=0;i<6;++i) {
		b.op(0x0669+i); b.pShortStr("EXHALE"); b.pI8(i/2==1 ? 7 : 1);
		vec(1,0,0);
		if (i&1) vec(1,0,0);
		b.pI8(0); b.pGlobal(4*i);
		b.op(0x064C); b.pGlobal(4*i);
	}
	b.op(0x0883); b.pGlobal(0); b.pI8(1); b.pI8(8);
	smoke();
	b.op(0x016F); b.pI8(0); vec(0,0,2); b.pF32(45); b.pF32(2);
	for (int i=0;i<4;++i) b.pI8(100);
	b.op(0x024F); vec(1,2,3); b.pF32(1);
	for (int i=0;i<5;++i) b.pI8(8);
	b.op(0x09E5); vec(1,2,3); b.pI8(100); b.pI8(30); b.pI8(10); b.pF32(5);
	b.op(0x03A1); vec(1,2,3); b.pF32(6);
	b.op(1); b.pI8(0);
	smoke();
	b.op(1); b.pI8(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(-1,0,0,0)==1);
	assert(vm.startThread(0)>=0);
	vm.update(16);
	auto& fx=vm.effects;
	for (int i=0;i<6;++i) {
		auto* s=fx.find(vm.globalInt(i*4),false);
		assert(s && s->playing && s->kind==scm::WorldEffects::Smoke);
	}
	assert(fx.slots[16].z>.7f && fx.slots[19].y>.99f && fx.bindings[3].drift[1]>.99f);
	assert(host.radius==3 && fx.coronaCount==1 && fx.coronas[0].r==100);
	assert(fx.shadowCount==1 && fx.shadows[0].alpha==100 && fx.fades[0].alpha);
	assert(fx.puffs[0].life==1000);
	host.px=7;
	for (bool smokeOn : {false,true}) for (bool fireOn : {false,true}) {
		particles::enabled=smokeOn;
		particles::flames=fireOn;
		assert(particles::visible(false)==smokeOn && particles::visible(true)==fireOn);
	}
	particles::enabled=false;
	vm.update(100);
	particles::enabled=true;
	assert(fx.slots[16].x==8 && !fx.puffs[1].life && fx.puffs[0].sprite.x>1.19f);
	assert(!fx.shadowCount && !fx.coronaCount);
	vm.entityRemoved(scm::Parent::Object,1);
	assert(!fx.find(vm.globalInt(16),false) && fx.find(vm.globalInt(0),false));
	vm.update(1000);
	assert(!fx.puffs[0].life && !fx.fades[0].alpha);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] Particle bindings, smoke toggle and transient draws");
}

static void testPropPhysicsCommands() {
	struct PhysicsHost : MockHost {
		bool doesCarExist(int h) override { return h == 7 || h == 8; }
		bool carPose(int h, scm::ObjectPose& pose) override {
			if (!doesCarExist(h)) return false;
			pose = {};
			pose.pos[0] = 10; pose.pos[1] = 20; pose.pos[2] = 30;
			pose.rotate(90,0,90);
			return true;
		}
	} host;
	Builder b;
	auto cmd = [&](int op, int h=1) { b.op(op); b.pI8(h); };
	auto vec = [&](float x,float y,float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	cmd(0x035C); b.pI8(7); vec(1,2,3);
	cmd(0x07C4); vec(0,0,2); b.pF32(2);
	cmd(0x07C4); vec(0,0,0); b.pF32(0); // reject a degenerate quaternion
	cmd(0x07C3); for (int i=0; i<4; ++i) b.pGlobal(i*4);
	cmd(0x08D2); b.pF32(.5f);
	cmd(0x0906); b.pF32(20);
	cmd(0x0908); b.pF32(12.5f);
	cmd(0x0906); b.pF32(-1);
	cmd(0x0907); b.pGlobal(16);
	cmd(0x0909); b.pGlobal(20);
	cmd(0x0909,99); b.pGlobal(24);
	wait();
	cmd(0x0815); vec(14,21,32);
	cmd(0x05A7); vec(3,1,2);
	wait();
	cmd(0x035C); b.pI8(8); vec(0,0,0);
	cmd(0x050E); b.pI8(7);
	wait();
	cmd(0x0723); b.pI8(1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(-2,0,0,0) == 1);
	auto& o = *host.objects.get(1);
	assert(vm.startThread(0) >= 0);
	vm.update(20);
	assert(o.pos[0] == 13 && o.pos[1] == 21 && o.pos[2] == 32 && o.parent == scm::Parent::None);
	assert(o.scale == .5f && vm.globalFloat(16) == 20 && vm.globalFloat(20) == 12.5f && !vm.globalFloat(24));
	assert(fabsf(vm.globalFloat(8)-.707107f) < .00001f && vm.globalFloat(8) == vm.globalFloat(12));
	vm.update(20);
	assert(o.dynamic && o.heading == 90 && o.velocity[0] == 49 && o.velocity[1] == 3 && o.velocity[2] == 2);
	vm.update(20);
	assert(!host.touchesObject(scm::Parent::Car,7,o) && host.touchesObject(scm::Parent::Car,8,o));
	host.objects.detachChildren(scm::Parent::Car,7);
	assert(host.touchesObject(scm::Parent::Car,7,o));
	host.objects.blast(9,20,30,2,40,0,false);
	assert(o.velocity[0] == 50 && o.angular[1] < -45 && o.angular[1] > -46);
	vm.update(20);
	assert(!o.health && o.damaged && !o.dynamic && o.dirty && host.objects.get(1));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes && !vm.stats().activeThreads);
	for (int axis=0; axis<3; ++axis) {
		scm::ObjectPose p{}, copy{};
		p.rotate(axis==0 ? 180 : 0,axis==1 ? 180 : 0,axis==2 ? 180 : 0);
		float q[4];
		p.quaternion(q);
		assert(copy.setQuaternion(q[0],q[1],q[2],q[3]));
		for (int i=0; i<3; ++i) for (int j=0; j<3; ++j)
			assert(fabsf(copy.basis[i][j]-p.basis[i][j]) < .00001f);
	}
	puts("  [PASS] prop placement, pair exclusions, velocity, mass, scale, break and quaternions");
}

static void testObjectMotion() {
	struct MotionHost : MockHost {
		bool blocked = true;
		bool objectBlocked(int, const scm::ObjectPose&) override { return blocked; }
		bool getCarPos(int h, float& x, float& y, float& z) override {
			x = 10; y = 20; z = 30;
			return h == 7;
		}
		float getCarHeading(int) override { return 90; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto vec = [&](float x, float y, float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto slide = [&] {
		b.op(0x034E); b.pI8(1); vec(3,-1,0); vec(2,2,0); b.pI8(1); wait();
	};
	auto turn = [&] {
		b.op(0x034D); b.pI8(1); b.pF32(10); b.pF32(12); b.pI8(0); wait();
	};
	auto attach = [&](int op, int h, int parent) {
		b.op(op); b.pI8(h); b.pI8(parent); vec(0,2,1); vec(0,0,90);
	};
	auto attached = [&](bool neg = false) { b.op(0x0685, neg); b.pI8(1); wait(); };
	slide(); slide(); slide(); turn(); turn();
	attach(0x0681, 2, 7);
	attach(0x069A, 1, 2);
	attach(0x069A, 2, 1); // invalid cycle must leave the car link intact
	attached();
	attach(0x069B, 2, 1);
	attached();
	b.op(0x01BB); b.pI8(1); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);
	attached(); // follow player movement across a WAIT
	b.op(0x0682); b.pI8(1); vec(0,90,5); b.pI8(1);
	attached(true);
	attach(0x069A, 1, 2);
	b.op(0x0108); b.pI8(2);
	attached(true);
	b.op(0x004E);

	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(-1,0,0,0) == 1 && host.createObject(-2,0,0,0) == 2);
	host.setObjectHeading(1,350);
	auto* o = host.objects.get(1);
	o->record = true;
	const int tid = vm.startThread(0);
	auto step = [&](bool result) {
		vm.update(20);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
		assert(vm.thread(tid)->condResult == result);
	};
	step(false);
	assert(o->collided && o->pos[0] == 0);
	host.blocked = false;
	step(false);
	assert(o->pos[0] == 2 && o->pos[1] == -1);
	step(true);
	assert(o->pos[0] == 3);
	step(false);
	assert(o->heading == 2);
	step(true);
	assert(o->heading == 10);
	step(true);
	assert(host.objects.get(2)->parent == scm::Parent::Car);
	assert(fabsf(o->pos[0]-8) < .001f && fabsf(o->pos[1]-18) < .001f && o->pos[2] == 32);
	assert(fabsf(o->heading-270) < .001f);
	step(true);
	assert(fabsf(o->pos[0]+2) < .001f && fabsf(o->pos[1]-2) < .001f);
	host.px = 7;
	step(true);
	assert(fabsf(o->pos[0]-5) < .001f && fabsf(vm.globalFloat(0)-5) < .001f);
	step(true);
	assert(o->dynamic && o->angular[2] && fabsf(o->velocity[0]+5) < .001f);
	step(true);
	assert(host.createObject(-3,0,0,0) == 2 && o->parent == scm::Parent::None);
	// Tilt the parent by 90 degrees. Its forward direction is now vertical.
	auto* parent = host.objects.get(2);
	parent->rotate(90,0,0);
	scm::ObjectPose local{};
	local.rotate(0,0,0);
	local.pos[1] = 4;
	assert(host.attachObject(1, scm::Parent::Object, 2, local));
	assert(fabsf(o->pos[2]-4) < .001f);
	assert(!host.attachObject(1, scm::Parent::Object, 1, local));
	assert(!host.attachObject(1, scm::Parent::Car, -1, local));
}

static void testPropMotion() {
	Builder b;
	auto flag=[&](int v){ b.op(0x0392); b.pI8(1); b.pI8(v); };
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto vector=[&](int opcode,float x,float y,float z) {
		b.op(opcode); b.pI8(1); b.pF32(x); b.pF32(y); b.pF32(z);
	};
	flag(1);
	vector(0x0381,3,4,5); vector(0x038C,-2,0,1);
	vector(0x05A2,10,15,0); vector(0x05A1,5,0,-10); wait();
	flag(0); wait();
	flag(1); wait();
	b.op(0x004E);
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(host.createObject(1230,1,0,0)==1 && vm.startThread(0)>=0);
	auto& o=*host.objects.get(1);
	vm.update(16);
	assert(o.dynamic && o.uprooted && o.velocity[0]==1 && o.velocity[1]==4 && o.velocity[2]==6);
	assert(o.angular[0]==15 && o.angular[1]==15 && o.angular[2]==-10);
	o.setMotion(false,true,4,NAN,0);
	assert(o.velocity[0]==1 && o.velocity[1]==4);
	vm.update(16);
	assert(!o.dynamic && !o.uprooted);
	for (int i=0;i<3;++i) assert(!o.velocity[i] && !o.angular[i]);
	vm.update(16);
	o.rest();
	host.objects.blast(0,0,0,2,20,0,false);
	assert(o.dynamic && o.velocity[0]>0);
	o.setDynamic(false);
	host.objects.blast(0,0,0,2,20,0,false);
	assert(!o.dynamic && !o.velocity[0]);
}

static void testPropCollisions() {
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto cmd=[&](int op,int value) { b.op(op); b.pI8(1); b.pI8(value); };
	auto contact=[&] { b.op(0x04DA); b.pI8(1); wait(); };
	cmd(0x04D9,1); cmd(0x07F7,0); wait();
	contact();
	cmd(0x04D9,1); cmd(0x07F7,1); contact();
	contact();
	cmd(0x0723,4); wait();
	cmd(0x0723,4); wait();
	cmd(0x0723,1); wait();
	cmd(0x0723,1); wait();
	b.op(0x004E);
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(-264,0,0,0)==1);
	auto* o=host.objects.get(1);
	const int tid=vm.startThread(0);
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	tick();
	o->impact(20,true,scm::Rammed);
	assert(tick() && o->health==1000);
	assert(!tick());
	o->impact(20,true,scm::Rammed);
	assert(tick() && o->health==800 && o->matchesCause(scm::Rammed));
	assert(host.objectState(-264,0,0,0,0,false)==scm::Host::Damaged);
	assert(!host.objectState(-264,0,0,0,-1,false));
	assert(!host.objectState(-264,0,0,0,1,true));
	tick();
	assert(!o->health && host.objectState(-264,0,0,0,0,true));
	tick();
	int n=0;
	for (const auto& p:vm.effects.puffs) if (p.life && p.type==scm::WorldEffects::Puff::Fragment) ++n;
	assert(n==6);
	vm.effects.tick(1000);
	o->setHealth(1000);
	particles::enabled=false;
	tick();
	particles::enabled=true;
	assert(!o->health);
	for (const auto& p:vm.effects.puffs) assert(!p.life);
	o->setHealth(1000);
	tick();
	n=0;
	for (const auto& p:vm.effects.puffs) if (p.life) ++n;
	assert(n==3 && !o->health);
}

static void testObjectDamage() {
	Builder b;
	auto cmd = [&](int op) { b.op(op); b.pI8(2); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto proof = [&](bool enabled) {
		cmd(0x09CA);
		for (int i = 0; i < 5; ++i) b.pI8(i == 0 && enabled);
	};
	auto query = [&](int cause) { cmd(0x08FF); b.pI8(cause); wait(); };
	auto smashed = [&](float radius) {
		b.op(0x07F0); b.pF32(0); b.pF32(0); b.pF32(0); b.pF32(radius); b.pI16(-264); wait();
	};
	cmd(0x0875); b.pI8(1); proof(true); query(0);
	proof(false); query(22);
	query(22);
	cmd(0x0900); query(22);
	cmd(0x0366); wait();
	smashed(3);
	cmd(0x0875); b.pI8(0); wait();
	query(scm::Blast);
	smashed(1); smashed(2); smashed(3);
	cmd(0x0900); query(scm::Blast);
	b.op(0x004E);
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(-264, 0, 0, 0) == 1);
	assert(host.createObject(-264, 2, 0, 0) == 2);
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	auto* o = host.objects.get(2);
	using R = scm::EntityRules;
	assert(!tick() && o->rules.flags == (R::OnlyPlayer | R::Bullet));
	o->hit(20, R::Bullet, 22, true);
	assert(!tick() && o->health == 1000 && o->rules.flags == R::OnlyPlayer);
	o->hit(25, R::Bullet, 22, true);
	o->impact(80);
	host.objects.blast(2, 0, 0, 1, 1000, 0, false);
	assert(tick() && o->health == 975);
	assert(!tick() && tick() && !tick());
	tick();
	assert(!o->rules.flags);
	host.objects.blast(2, 0, 0, 1, 1000, 0, false);
	assert(tick() && !o->health && host.objects.get(1)->health == 1000);
	assert(!tick() && tick());
	o->area = 1;
	assert(!tick() && !tick());
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] prop proofs, player-only damage, independent cause clear and non-nearest smashed prop");
}

static void testReleaseAndCollision() {
	struct Host : MockHost {
		bool objectBlocked(int,const scm::ObjectPose&) override { return true; }
	} host;
	Builder b;
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto flag=[&](int op,int h) { b.op(op); b.pI8(h); };
	flag(0x01C4,1); flag(0x01C4,2); flag(0x01C4,3);
	flag(0x0382,1); b.pI8(0); flag(0x09FC,1); wait();
	flag(0x0382,1); b.pI8(1); flag(0x09FC,1); wait();
	flag(0x01C7,2); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	for (int h=1;h<=3;++h) assert(host.createObject(-264,100,0,0)==h);
	auto* o=host.objects.get(1);
	auto* attached=host.objects.get(3);
	attached->parent=scm::Parent::Char;
	attached->parentHandle=1;
	contacts::recent.object(contacts::Player,1);
	const int t=vm.startThread(0);
	vm.update(16);
	assert(!vm.thread(t)->condResult && !o->collision && o->visible);
	assert(!contacts::recent.hitObject(contacts::Player,1));
	vm.update(1000);
	assert(vm.thread(t)->condResult && o->collision && !o->collided);
	host.px=99;
	vm.update(4000);
	assert(o->used && !o->unusedMs && !host.objects.get(2)->released);
	host.px=0;
	vm.update(4999);
	assert(o->used);
	vm.update(1);
	assert(!host.objects.get(1) && host.objects.get(2) && attached->used);
	assert(host.createObject(11,0,0,0)==1 && !host.objects.get(1)->released);
	host.objects.connectLods(1,2);
	host.objects.get(1)->released=true;
	assert(!host.objects.disposable(1));
	host.objects.get(2)->released=true;
	assert(host.objects.disposable(1) && host.objects.disposable(2));
	assert(!host.objects.disposable(3));
}

static void testThreadRoutesAndWarp() {
	struct Host : MockHost {
		int goal[2]{}, driver=101, clears=0;
		bool doesCharExist(int a) override { return a==100 || a==101; }
		bool isCharDead(int a) override { return !doesCharExist(a); }
		bool isCarDead(int c) override { return c!=2; }
		int driverOf(int) override { return driver; }
		void taskWalk(int a,float x,float,float,int,int,int) override { goal[a-100]=int(x); }
		void taskClear(int a) override { assert(a==100); ++clears; }
		void taskEnterDriver(int a,int car,int timeout,bool instant) override {
			assert(a==100 && car==2 && timeout==-1 && instant && clears==1);
			driver=a;
		}
		void retireActor(int a) override { assert(a==100); driver=0; }
	} host;
	Builder b;
	auto wait=[&]{ b.op(1); b.pI8(0); };
	auto route=[&](int x) { b.op(0x05D6); b.op(0x05D7); b.pF32(x); b.pF32(0); b.pF32(0); };
	auto follow=[&](int a) { b.op(0x05D8); b.pI8(a); b.pI8(4); b.pI8(0); };
	auto warp=[&]{ b.op(0x036A); b.pI8(100); b.pI8(2); };
	route(12); wait(); follow(100); wait();
	b.op(0x05B9); b.pI8(100); b.pI8(-1);
	warp(); wait();
	warp();
	b.op(0x062E); b.pI8(100); b.pI16(0x05B9); b.pGlobal(0); wait();
	b.op(0x034F); b.pI8(100); b.op(0x004E);
	const auto second=b.pos();
	route(29); follow(101); b.op(0x05D6); b.op(0x05D6); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0 && vm.startThread(second)>=0);
	vm.update(16);
	vm.update(16);
	assert(host.goal[1]==29 && host.goal[0]==12);
	vm.update(16);
	assert(host.driver==101 && !host.clears);
	host.driver=0;
	vm.update(16);
	assert(host.driver==100 && vm.globalInt(0)==7);
	assert(vm.groups().assign(0,100,false));
	vm.update(16);
	assert(!host.driver && vm.groups().entries[0].slot(100)<0);
}

static void testScriptObjects() {
	Builder b;
	auto vec = [&](float x, float y, float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto create = [&](int off) { b.op(0x029B); b.pI16(-264); vec(10,20,30); b.pGlobal(off); };
	auto cmd = [&](int op) { b.op(op); b.pGlobal(0); };
	auto set = [&](int op, int value) { cmd(op); b.pI16(value); };
	auto wait = [&]() { b.op(1); b.pI8(0); };
	create(0);
	cmd(0x0453); vec(0,0,90);
	cmd(0x0400); vec(1,2,3); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	set(0x0750,0); set(0x0566,13); set(0x0382,0); set(0x0550,1); set(0x0392,1);
	cmd(0x0381); vec(1,2,3);
	cmd(0x038C); vec(2,3,4);
	set(0x04D9,1); set(0x07F7,1);
	cmd(0x09CA); for (int i = 0; i < 5; ++i) b.pI8(i == 3);
	set(0x071F,100);
	cmd(0x071E); b.pGlobal(16);
	cmd(0x0366); wait();
	cmd(0x04DA); wait();
	set(0x071F,0);
	b.op(0x0716); vec(10,20,30); b.pF32(1); b.pI16(-264); b.pI8(1); b.pI8(0); wait();
	cmd(0x01C7);
	create(20); create(24);
	b.op(0x01C4); b.pGlobal(24);
	b.op(0x00D8);
	b.op(0x071E); b.pI8(-1); b.pGlobal(28);
	b.op(0x004E);
	scm::Vm vm;
	MockHost host;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	int tid = vm.startThread(0, 0, "props", true);
	vm.update(16);
	auto* o = host.objects.get(vm.globalInt(0));
	assert(o && !o->visible && !o->collision && o->dynamic && o->frozen && o->area == 13);
	assert(o->velocity[0] == 3 && o->velocity[1] == 5 && o->velocity[2] == 7);
	assert(fabsf(vm.globalFloat(4)-8) < .001f && fabsf(vm.globalFloat(8)-21) < .001f);
	assert(vm.globalFloat(12) == 33 && vm.globalInt(16) == 100 && vm.thread(tid)->condResult);
	o->impact(15);
	assert(o->health == 100 && !o->collided);
	host.setObjectCollision(vm.globalInt(0),true);
	o->impact(15);
	assert(o->health == 100 && o->collided);
	vm.update(16);
	assert(vm.thread(tid)->condResult);
	vm.update(16);
	assert(vm.thread(tid)->condResult && !o->health);
	vm.update(16);
	assert(!vm.stats().stubbedOpcodes && !vm.thread(tid)->faulted && !vm.globalInt(28));
	assert(o->used && !o->released && !host.doesObjectExist(vm.globalInt(20)));
	assert(host.objects.get(vm.globalInt(24))->released);
	for (int i = 0; i < scm::ObjectPool::Capacity-1; ++i) assert(host.createObject(-1,0,0,0));
	assert(!host.createObject(-1,0,0,0) && o->model == -264);
}

static void testSpatialCommands() {
	struct SpatialHost : MockHost {
		int rings = 0;
		bool doesCharExist(int h) override { return h == 1 || h == 100 || h == 101; }
		bool getCharPos(int h, float& x, float& y, float& z) override {
			x = 10; y = 20; z = 30;
			return doesCharExist(h);
		}
		int passengerCar(int h) override { return h == 100 ? 3 : h == 101 ? 4 : 0; }
		bool getCarPos(int h, float& x, float& y, float& z) override {
			x = 11; y = 22; z = 33;
			return h == 3 || h == 4;
		}
		bool carPose(int h, scm::ObjectPose& pose) override {
			pose.rotate(90, 0, 0);
			return getCarPos(h, pose.pos[0], pose.pos[1], pose.pos[2]);
		}
		float getCarSpeed(int h) override { return h == 4 ? -.2f : 0; }
		void drawLocation(float x, float y, float z, float radius) override {
			assert(x == 11 && y == 22 && z == 33 && radius == 1);
			++rings;
		}
	} host;
	host.phead = 90;
	Builder b;
	std::vector<bool> expected;
	auto check = [&](bool yes) { expected.push_back(yes); b.op(1); b.pI8(0); };
	auto box = [&](int op, int h, int dims, int offset, bool result) {
		b.op(op); b.pI8(h);
		for (int delta : {1, -1})
			for (int i = 1; i <= dims; ++i) b.pF32(offset*i + delta);
		b.pI8(0); check(result);
	};
	auto locate = [&](int op, int h, int dims, int offset, bool result) {
		b.op(op); b.pI8(h);
		for (int i = 1; i <= dims; ++i) b.pF32(offset*i);
		for (int i = 1; i <= dims; ++i) b.pF32(i);
		b.pI8(0); check(result);
	};
	for (int h : {1, 100, 101, -1}) {
		b.op(0x0449); b.pI8(h); check(h >= 100);
		b.op(0x044B); b.pI8(h); check(h == 1);
		b.op(0x02A0); b.pI8(h); check(h == 1 || h == 100);
	}
	for (int h : {3, 4, -1}) {
		b.op(0x01C1); b.pI8(h); check(h == 3);
	}
	for (int d : {2, 3}) {
		for (int h : {1, 100, 101}) {
			for (int mode = 0; mode < 3; ++mode) {
				const bool matches = !mode || (mode == 1) == (h == 1);
				for (int base : {0x0202, 0x0471}) {
					b.op(base + (d-2)*3 + mode); b.pI8(h); b.pI8(base == 0x0202 ? 3 : 1);
					for (int i = 1; i <= d; ++i) b.pF32(i);
					b.pI8(0); check(matches);
				}
				locate((d == 2 ? 0x00EF : 0x0101) + mode, h, d, 11, matches && h != 101);
				box((d == 2 ? 0x01A3 : 0x01A8) + mode, h, d, 10, matches && h != 101);
				if (mode) box((d == 2 ? 0x01A0 : 0x01A5) + mode, h, d, 10, matches);
			}
		}
		for (int h : {3, 4, 9}) {
			box(d == 2 ? 0x00B0 : 0x00B1, h, d, 11, h != 9);
			box(d == 2 ? 0x01AB : 0x01AC, h, d, 11, h == 3);
			locate(d == 2 ? 0x01AE : 0x01B0, h, d, 10, h == 3);
		}
		for (int h : {1, 9}) {
			box(d == 2 ? 0x04E9 : 0x04EA, h, d, 11, h == 1);
			locate(d == 2 ? 0x04E5 : 0x04E6, h, d, 10, h == 1);
		}
	}
	b.op(0x0205); b.pI8(1); b.pI8(3); b.pF32(1); b.pF32(2); b.pF32(2.99f); b.pI8(1); check(false);
	b.op(0x0471, true); b.pI8(1); b.pI8(9); b.pF32(100); b.pF32(100); b.pI8(1); check(true);
	// Object 2 is attached to 1. Do not yield between the move and query.
	b.op(0x069A); b.pI8(2); b.pI8(1);
	b.pF32(1); b.pF32(2); b.pF32(3);
	b.pF32(0); b.pF32(0); b.pF32(0);
	b.op(0x01BC); b.pI8(1); b.pF32(9); b.pF32(18); b.pF32(27);
	b.op(0x0474); b.pI8(1); b.pI8(2); b.pF32(0); b.pF32(0); b.pF32(0); b.pI8(0); check(true);
	b.op(0x01BC); b.pI8(1); b.pF32(9); b.pF32(18); b.pF32(50);
	box(0x04E9, 2, 2, 10, true);
	box(0x04EA, 2, 3, 10, false);
	for (int op : {0x0407, 0x04C4}) {
		b.op(op); b.pI8(op == 0x0407 ? 3 : 1); b.pF32(1); b.pF32(2); b.pF32(3);
		for (int i = 0; i < 3; ++i) b.pGlobal((op == 0x0407 ? 0 : 12) + 4*i);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(1, 11, 22, 33) == 1);
	assert(host.createObject(2, 0, 0, 0) == 2);
	int tid = vm.startThread(0);
	assert(tid >= 0);
	for (bool result : expected) {
		vm.update(16);
		assert(vm.thread(tid)->condResult == result && !vm.thread(tid)->faulted);
	}
	vm.update(16);
	const float offsets[] = {12, 19, 35, 8, 21, 33};
	for (int i = 0; i < 6; ++i) assert(fabsf(vm.globalFloat(4*i) - offsets[i]) < .001f);
	assert(host.rings == 1 && !vm.stats().activeThreads && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] spatial predicates, stop thresholds, reversed bounds, missing handles and 3D offsets");
}

static void testWorldCommands() {
	struct WorldHost : MockHost {
		peddata::Zone zone{};
		peddata::Zone* scriptZone(const char* name) override {
			return !strcmp(name, "GAN1") ? &zone : nullptr;
		}
		bool getCharPos(int actor, float& x, float& y, float& z) override {
			if (actor != 100) return MockHost::getCharPos(actor, x, y, z);
			x = 20; y = 30; z = 40;
			return true;
		}
		int passengerCar(int actor) override { return actor == 100 ? 3 : 0; }
		bool allWheelsDown(int car) override { return car == 3; }
		bool doesPickupExist(int pickup) override { return pickup == 7; }
	} host;
	Builder b;
	b.op(0x0767); b.pShortStr("GAN1"); b.pI8(12);
	b.op(0x0767); b.pShortStr("GAN1"); b.pI8(20);
	b.op(0x0874); b.pShortStr("GAN1"); b.pI8(19);
	b.op(0x076A); b.pShortStr("GAN1"); b.pI16(300);
	b.op(0x076B); b.pShortStr("GAN1"); b.pGlobal(0);
	b.op(0x076C); b.pShortStr("GAN1"); b.pI8(1); b.pI8(25);
	b.op(0x076D); b.pShortStr("GAN1"); b.pI8(1); b.pLocal(0);
	b.op(0x076C); b.pShortStr("GAN1"); b.pI8(9); b.pLocal(0);
	b.op(0x076D); b.pShortStr("GAN1"); b.pI8(9); b.pGlobal(4);
	b.op(0x076D); b.pShortStr("GAN1"); b.pI8(-1); b.pGlobal(8);
	b.op(0x076C); b.pShortStr("GAN1"); b.pI8(10); b.pI8(99);
	b.op(0x076B); b.pShortStr("MISSING"); b.pGlobal(12);
	std::vector<bool> expected;
	auto expect = [&](bool value) {
		b.op(0x004D); const auto skip = b.pos() + 1; b.pI32(0);
		b.op(0x0004); b.pGlobal(16 + 4 * expected.size()); b.pI8(1);
		b.patchI32(skip, b.pos());
		expected.push_back(value);
	};
	for (int id : {3, 7, -1}) {
		b.op(0x09D0); b.pI8(id); expect(id == 3);
		b.op(0x09D1, true); b.pI8(id); expect(id != 7);
	}
	for (int actor : {1, 100, 101}) {
		for (int dims : {2, 3}) {
			for (int mode = 0; mode < 3; ++mode) {
				b.op((dims == 2 ? 0x00EC : 0x00FE) + mode); b.pI8(actor);
				b.pF32(20); b.pF32(30); if (dims == 3) b.pF32(40);
				for (int i = 0; i < dims; ++i) b.pF32(1);
				b.pI8(0);
				expect(actor == 100 && mode != 1);
			}
			b.op(dims == 2 ? 0x00A3 : 0x00A4); b.pI8(actor);
			for (int delta : {1, -1})
				for (int i = 0; i < dims; ++i) b.pF32(20 + 10 * i + delta);
			b.pI8(0);
			expect(actor == 100);
		}
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0, 0, "world") >= 0);
	vm.update(16, 256);
	assert(host.zone.popType == 12 && host.zone.races == 3 && host.zone.dealer == 255);
	assert(host.zone.gang[1] == 25 && host.zone.gang[9] == 25);
	assert(vm.globalInt(0) == 255 && vm.globalInt(4) == 25 && !vm.globalInt(8) && !vm.globalInt(12));
	for (size_t i = 0; i < expected.size(); ++i) assert(vm.globalInt(16 + i * 4) == expected[i]);
	assert(!vm.stats().activeThreads && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] zone state, actor positions, wheel and pickup conditions");
}

static void testSwitchContinuation() {
	Builder b;
	uint32_t start[3];
	for (int i = 0; i < 3; ++i) {
		start[i] = b.pos();
		b.op(0x0871); b.pI8(i ? -1 : 7); b.pI8(8); b.pI8(i == 1);
		const auto def = b.pos() + 1; b.pI32(0);
		for (int k = 0; k < 7; ++k) { b.pI8(k); b.pI32(0); }
		b.op(0x0872); b.pI8(7);
		const auto match = b.pos() + 1; b.pI32(0);
		for (int k = 0; k < 8; ++k) { b.pI8(-1); b.pI32(0); }
		for (int result : {4, 3, 2, 1}) {
			if (result == (i == 2 ? 3 : 2)) b.patchI32(def, b.pos());
			if (result == 1) b.patchI32(match, b.pos());
			b.op(0x0004); b.pGlobal(4 * i); b.pI8(result);
			b.op(0x004E);
		}
	}
	scm::Vm vm;
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	for (auto ip : start) assert(vm.startThread(ip) >= 0);
	for (int tick = 0; tick < 4; ++tick) vm.update(16, 1);
	for (int i = 0; i < 3; ++i) assert(vm.globalInt(4 * i) == i + 1);
	assert(!vm.stats().activeThreads && !vm.stats().unknownOpcodes);
	puts("  [PASS] interleaved switch continuation, default and padding");
}

static void testMissionCommands() {
	struct Host : MockHost {
		int attempts = 0, best = 0;
		float record = 0;
		bool deleted = false, logged = false;
		int createCheckpoint(int type, float x, float y, float z, float nx, float ny, float nz, float r) override {
			assert(type == 2 && x == 1 && y == 2 && z == 3 && nx == 4 && ny == 5 && nz == 6 && r == 7);
			return 42;
		}
		void deleteCheckpoint(int h) override { assert(h == 42); deleted = true; }
		void debugString(const char* s) override { assert(strlen(s) == 128); logged = true; }
		void setIntStat(int id, int n) override { (id == 146 ? attempts : best) = n; }
		int getIntStat(int id) override { return id == 146 ? attempts : best; }
		void setFloatStat(int, float v) override { record = v; }
		float getFloatStat(int) override { return record; }
	} host;
	Builder b;
	b.op(0x05B6);
	for (int i = 0; i < 128; ++i) b.u8('Z');
	b.op(0x06D5); b.pI8(2);
	for (int i = 1; i <= 7; ++i) b.pF32(i);
	b.pGlobal(0);
	b.op(0x06D6); b.pGlobal(0);
	b.op(0x0317); b.op(0x0317);
	for (int v : {4, 2}) {
		b.op(0x0627); b.pI8(1); b.pI8(v);
		b.op(0x0628); b.pI8(2); b.pF32(v);
	}
	b.op(0x0625); b.pI8(1); b.pI8(3);
	b.op(0x0626); b.pI8(2); b.pF32(1.25f);
	b.op(0x0A10); b.pI8(1); b.pI8(6);
	b.op(0x0A1F); b.pI8(2); b.pF32(0.5f);
	b.op(0x01BD); b.pGlobal(4);
	b.op(0x0001); b.pI8(20);
	b.op(0x01BD); b.pGlobal(8);
	for (bool neg : {true, false}) {
		b.op(0x02C1, neg); // no road cells available in this host
		for (int i = 0; i < 3; ++i) b.pF32(1);
		for (int i = 0; i < 3; ++i) b.pLocal(i);
		auto branch=[&](int offset) {
			b.op(0x004D); const auto skip = b.pos() + 1; b.pI32(0);
			b.op(0x0004); b.pGlobal(offset); b.pI8(1);
			b.patchI32(skip, b.pos());
		};
		branch(neg ? 12 : 16);
		b.op(0x09A8, neg); b.pI8(100); // No resident actor in this host.
		branch(neg ? 20 : 24);
		b.op(0x0735, neg); b.pI8(0); // PS2 keyboard still uses the metadata fallback.
		branch(neg ? 28 : 32);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	for (int i = 0; i < 3; ++i) vm.update(16, 256);
	assert(host.deleted && host.logged && host.attempts == 2 && host.best == 7 && host.record == 3.25f);
	assert(vm.globalInt(4) == 16 && vm.globalInt(8) == 48);
	assert(vm.globalInt(12) == 1 && vm.globalInt(16) == 0);
	assert(vm.globalInt(20) == 1 && vm.globalInt(24) == 0);
	assert(vm.globalInt(28) == 1 && vm.globalInt(32) == 0);
	assert(!vm.stats().activeThreads && vm.stats().stubbedOpcodes == 2 && !vm.stats().unknownOpcodes);
	puts("  [PASS] checkpoint, raw string, stats, timer and fallback conditions");
}

static void testAnimationTasks() {
	struct ActorHost : MockHost {
		int plays = 0;
		void playAnimation(int actor, const scm::Animation& a) override {
			assert(actor == 100 && !strcmp(a.name, "BRB_Cut") && !strcmp(a.block, "HAIRCUTS"));
			assert(a.ms == -1 && a.loop && a.lockX && !a.lockY && a.hold && a.blend == 8);
			assert(a.task == (plays ? 0x0812 : 0x0605));
			++plays;
		}
		float animationCommand(int actor, int op, const char* name, float value) override {
			assert(actor == 100);
			if (op == 0x062E) return value == 0x0605 ? 1 : 7;
			assert(!strcmp(name, "BRB_Cut"));
			switch (op) {
			case 0x0611: return 1;
			case 0x0613: return 0.25f;
			case 0x061A: return 1700;
			case 0x0614: assert(value == 0.75f); break;
			case 0x0612: assert(value == 1); break;
			case 0x0393: assert(value == 0.5f); break;
			default: assert(false);
			}
			return 0;
		}
	} host;
	Builder b;
	for (int op : {0x0605, 0x0812}) {
		b.op(op); b.pI8(100); b.pShortStr("BRB_Cut"); b.pShortStr("HAIRCUTS");
		b.pF32(8); b.pI8(1); b.pI8(1); b.pI8(0); b.pI8(1); b.pI8(-1);
	}
	auto cmd = [&](int op) { b.op(op); b.pI8(100); b.pShortStr("BRB_Cut"); };
	cmd(0x0393); b.pF32(0.5f);
	cmd(0x0612); b.pI8(1);
	cmd(0x0614); b.pF32(0.75f);
	cmd(0x0613); b.pGlobal(0);
	cmd(0x061A); b.pGlobal(4);
	cmd(0x0611);
	b.op(0x004D); auto skip = b.pos() + 1; b.pI32(0);
	b.op(0x062E); b.pI8(100); b.pI16(0x0605); b.pGlobal(8);
	b.patchI32(skip, b.pos());
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(host.plays == 2 && vm.globalFloat(0) == 0.25f && vm.globalFloat(4) == 1700);
	assert(vm.globalInt(8) == 1 && !vm.stats().activeThreads && !vm.stats().stubbedOpcodes);
	puts("  [PASS] scripted animation arguments, phase, speed, pause, duration and task status");
}

static void testEventPriority() {
	peds::PedEvent e{};
	assert(e.current(0)==-1);
	e.begin(7);
	assert(e.blocks(49) && !e.blocks(12) && !e.blocks(31));
	e.begin(49);
	assert(e.blocks(15) && !e.blocks(7));
	e.begin(36);
	assert(e.blocks(11) && !e.blocks(15));
	e.begin(1);
	assert(e.blocks(12) && !e.blocks(9));
	e.begin(15,3);
	assert(e.blocks(11) && !e.blocks(31));
	e.begin(31,4);
	assert(e.blocks(15) && !e.blocks(12));
	e.begin(12,8);
	assert(e.blocks(31) && !e.blocks(9));
	e.begin(9);
	e.advance(59);
	assert(e.blocks(12) && e.current(0)==9);
	e.advance(4);
	assert(!e.blocks(12) && e.current(0)==-1);
	e.begin(15,3);
	e.advance(60);
	assert(e.current(3)==15 && e.current(4)==-1);

	Builder b;
	for (int i=0;i<5;++i) { b.op(0x060A); b.pI8(i); b.pGlobal(i*4); }
	for (int i=0;i<80;++i) { b.op(0x0708); b.pGlobal(4); b.pI8(i); }
	b.op(0x07E5); b.pGlobal(4); b.pGlobal(20);
	b.op(0x0709); b.pGlobal(4); b.pI8(37); b.pI16(300);
	for (int i=0;i<4;++i) b.pF32(100);
	b.pI8(0); b.pI8(1);
	b.op(0x004E);
	scm::Vm vm;
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	using R=scm::Reaction;
	for (int i=0;i<6;++i) assert(vm.globalInt(i*4)>0);
	assert(vm.pedEventTask(vm.globalInt(0),R::Passive,13,3,false,0)==917);
	assert(vm.pedEventTask(vm.globalInt(8),R::Tough,36,1,false,0)==1000);
	assert(vm.pedEventTask(vm.globalInt(12),R::Weak,36,3,false,0)==911);
	assert(vm.pedEventTask(vm.globalInt(16),R::Normal,9,2,false,0)==1028);
	for (int event:{62,63}) {
		assert(vm.pedEventTask(vm.globalInt(16),R::Normal,event,1,false,0)==935);
		assert(vm.pedEventTask(vm.globalInt(16),R::Normal,event,1,true,0)==-1);
	}
	for (int i=0;i<80;++i) assert(vm.eventTask(vm.globalInt(20),i,1,false,0)==200);
	assert(vm.eventTask(vm.globalInt(4),37,3,false,0)==300);
	assert(vm.eventTask(vm.globalInt(4),37,3,true,0)==200);
	puts("  [PASS] event priority, mission decision files and independent response masks");
}

static void testEventRules() {
	Builder b;
	b.op(0x060A); b.pI8(1); b.pGlobal(0);
	auto add = [&](int task, float weight, bool car) {
		b.op(0x0709); b.pGlobal(0); b.pI8(15); b.pI16(task);
		b.pF32(0); b.pF32(weight); b.pF32(0); b.pF32(0);
		b.pI8(car); b.pI8(1);
	};
	add(200, 80, true);
	add(415, 20, false);
	b.op(0x07E5); b.pGlobal(0); b.pGlobal(4);
	b.op(0x0708); b.pGlobal(0); b.pI8(15);
	b.op(0x0001); b.pI8(0);
	add(1000, 100, false);
	b.op(0x065C); b.pGlobal(4);
	b.op(0x004E);
	scm::Vm vm;
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	const int original = vm.globalInt(0), copy = vm.globalInt(4);
	assert(original && copy && original != copy);
	assert(vm.eventTask(original, 15, 1, false, 80) == 200);
	assert(vm.eventTask(copy, 15, 1, false, 79) == 200);
	assert(vm.eventTask(copy, 15, 1, false, 80) == 415);
	assert(vm.eventTask(copy, 15, 1, true, 80) == 200);
	assert(vm.eventTask(copy, 15, 0, false, 80) == 200);
	assert(vm.eventTask(copy, 31, 1, false, 80) == -1);
	vm.update(16);
	assert(vm.eventTask(copy, 15, 1, false, 80) == -1);
	assert(vm.eventTask(original, 15, 1, false, 80) == 1000);
	assert(!vm.stats().activeThreads && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(vm.eventTask(original, 15, 1, false, 80) == -1);
	puts("  [PASS] weighted decision rules, relationship and vehicle filters, copy, clear and cleanup");
}

static void testScriptEffects() {
	struct EffectsHost : MockHost {
		bool requested = false;
		int assignments = 0;
		void requestAnimation(const char* name) override {
			assert(!strcmp(name, "HAIRCUTS"));
			requested = true;
		}
		bool animationLoaded(const char* name) override { return requested && !strcmp(name, "HAIRCUTS"); }
		void removeAnimation(const char* name) override { assert(animationLoaded(name)); requested = false; }
		void setCharReaction(int actor, int, scm::Reaction r) override {
			assert(actor == 100);
			assert(r == (assignments ? scm::Reaction::Weak : scm::Reaction::Tough));
			++assignments;
		}
	} host;
	Builder b;
	auto check = [&](int offset) {
		b.op(0x004D); const auto skip = b.pos() + 1; b.pI32(0);
		b.op(0x0004); b.pGlobal(offset); b.pI8(1);
		b.patchI32(skip, b.pos());
	};
	b.op(0x04ED); b.pShortStr("HAIRCUTS");
	b.op(0x04EE); b.pShortStr("HAIRCUTS"); check(8);
	b.op(0x04EF); b.pShortStr("HAIRCUTS");
	b.op(0x04EE, true); b.pShortStr("HAIRCUTS"); check(12);
	b.op(0x060A); b.pI8(2); b.pGlobal(0);
	b.op(0x07E5); b.pGlobal(0); b.pGlobal(4);
	b.op(0x065C); b.pGlobal(0);
	b.op(0x09F2, true); b.pGlobal(0); check(16);
	b.op(0x09F2); b.pGlobal(4); check(20);
	b.op(0x060B); b.pI8(100); b.pGlobal(0);
	b.op(0x060B); b.pI8(100); b.pGlobal(4);
	b.op(0x060B); b.pI8(100); b.pI32(65540);
	b.op(0x00D8);
	b.op(0x09F2, true); b.pGlobal(4); check(24);
	b.op(0x0169); b.pI16(300); b.pI8(-1); b.pI8(54);
	b.op(0x016A); b.pI8(100); b.pI8(0);
	b.op(0x016B); check(28);
	b.op(0x0001); b.pI8(50);
	b.op(0x016A); b.pI8(50); b.pI8(1);
	b.op(0x0001); b.pI8(50);
	b.op(0x016B, true); check(32);
	b.op(0x0001); b.pI8(0);
	b.op(0x016A); b.pI8(0); b.pI8(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16, 256);
	const auto& f = vm.fade();
	assert(!host.requested && host.assignments == 2 && vm.globalInt(0) != vm.globalInt(4));
	assert(f.r == 255 && !f.g && f.b == 54 && !f.alpha && f.active());
	vm.update(50, 256);
	assert(f.alpha == 15 && f.active());
	vm.update(25, 256);
	assert(f.alpha == 8 && f.active());
	vm.update(25, 256);
	assert(!f.alpha && !f.active());
	vm.update(16, 256);
	assert(f.alpha == 31 && !f.active());
	for (int i = 8; i <= 32; i += 4) assert(vm.globalInt(i) == 1);
	assert(!vm.stats().activeThreads && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(!f.alpha);
	puts("  [PASS] animation lifetime, decision handles, templates, cleanup and fade reversal");
}

static void testSequences() {
	struct SeqHost : MockHost {
		bool walking[2] = {}, animating[2] = {};
		int turns[2] = {}, cleared = 0, starts = 0;
		bool doesCharExist(int actor) override { return actor == 100 || actor == 101; }
		bool isCharDead(int actor) override { return !doesCharExist(actor); }
		void taskGoToCoord(int actor, float x, float y, float z, int mode) override {
			assert(doesCharExist(actor) && x == 5 && y == 6 && z == 7 && mode == 4);
			walking[actor - 100] = true;
			++starts;
		}
		bool walkingToGoal(int actor) override { return walking[actor - 100]; }
		void taskClear(int actor) override { walking[actor - 100] = false; ++cleared; }
		void playAnimation(int actor, const scm::Animation& a) override {
			assert(doesCharExist(actor) && !strcmp(a.block, "HAIRCUTS") && !strcmp(a.name, "BRB_Cut"));
			animating[actor - 100] = true;
		}
		float animationCommand(int actor, int op, const char*, float task) override {
			assert(op == 0x062E && task == 0x0605);
			return animating[actor - 100] ? 1 : 7;
		}
		void setCharHeading(int actor, float deg) override {
			assert(doesCharExist(actor) && deg == 90);
			++turns[actor - 100];
		}
	} host;
	Builder b;
	auto progress = [&](int offset) {
		b.op(0x0646); b.pI8(100); b.pGlobal(offset);
		b.op(0x062E); b.pI8(100); b.pI16(0x0618); b.pGlobal(offset + 4);
	};
	auto wait = [&]() { b.op(0x0001); b.pI8(0); };
	auto turn = [&]() { b.op(0x05D4); b.pI8(-1); b.pF32(90); };
	b.op(0x0615); b.pGlobal(0);
	b.op(0x05D3); b.pI8(-1); b.pGlobal(4); b.pF32(6); b.pF32(7); b.pI8(4); b.pI8(-1);
	b.op(0x0605); b.pI8(-1); b.pShortStr("BRB_Cut"); b.pShortStr("HAIRCUTS");
	b.pF32(8); b.pI8(0); b.pI8(0); b.pI8(0); b.pI8(0); b.pI8(-1);
	b.op(0x05B9); b.pI8(-1); b.pI8(32);
	turn();
	b.op(0x0616); b.pGlobal(0);
	wait();
	for (int actor : {100, 101}) { b.op(0x0618); b.pI8(actor); b.pGlobal(0); }
	b.op(0x061B); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0); // stale handle must not restart
	for (int offset = 8; offset <= 56; offset += 8) { progress(offset); wait(); }
	b.op(0x0687); b.pI8(101);
	b.op(0x004E);
	const auto repeat = b.pos();
	b.op(0x0615); b.pGlobal(0);
	for (int i = 0; i < 9; ++i) turn();
	b.op(0x0643); b.pGlobal(0); b.pI8(1);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x07A0); b.pI8(100); b.pGlobal(0); b.pI8(6); b.pI8(-1);
	b.op(0x061B); b.pGlobal(0);
	for (int offset : {64, 68, 72}) {
		b.op(0x0646); b.pI8(100); b.pGlobal(offset); wait();
	}
	b.op(0x0792); b.pI8(100);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	vm.setGlobalFloat(4, 5);
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(vm.globalInt(0) > 0 && host.starts == 0 && !host.animating[0]);
	vm.setGlobalFloat(4, 99); // recording captured the value
	vm.update(16);
	assert(host.starts == 2 && vm.globalInt(8) == 0 && vm.globalInt(12) == 1);
	vm.update(16);
	assert(vm.globalInt(16) == 0 && !host.animating[0]);
	host.walking[0] = false;
	vm.update(16);
	assert(vm.globalInt(24) == 1 && host.animating[0] && !host.animating[1]);
	vm.update(16);
	assert(vm.globalInt(32) == 1);
	host.animating[0] = false;
	vm.update(16);
	vm.update(16);
	assert(vm.globalInt(40) == 2 && vm.globalInt(48) == 2 && !host.turns[0]);
	vm.update(16);
	assert(vm.globalInt(56) == 3 && host.turns[0] == 1);
	vm.update(16);
	assert(host.cleared == 1 && !host.animating[1] && !vm.stats().activeThreads);
	for (int i = 0; i < 30; ++i) {
		assert(vm.startThread(repeat) >= 0);
		for (int n = 0; n < 4; ++n) vm.update(16);
		assert(vm.globalInt(64) == 6 && vm.globalInt(68) == 7 && vm.globalInt(72) == 6);
	}
	const int turns = host.turns[0];
	vm.update(16);
	assert(host.turns[0] == turns && !vm.stats().activeThreads && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] shared sequences, captured arguments, independent waits, early release, repeats and cancellation");
}

static void testFacingSequence() {
	struct FacingHost : scm::Host {
		int op=0, started=0;
		bool doesCharExist(int h) override { return h==1 || h==100; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		void taskFace(int actor,int target,float x,float y) override {
			assert(actor==100 && !op);
			if (!started) assert(target==1);
			else assert(!target && x==-5 && y==4);
			op=target ? 0x0639 : 0x06BA;
			++started;
		}
		bool walkActive(int actor,int command) override { return actor==100 && op==command; }
	} host;
	Builder b;
	b.op(0x0615); b.pGlobal(0);
	b.op(0x0639); b.pI8(-1); b.pI8(1);
	b.op(0x06BA); b.pI8(-1); b.pF32(-5); b.pF32(4); b.pF32(1);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	for (int i=0;i<3;++i) {
		b.op(1); b.pI8(0);
		for (int op:{0x0639,0x06BA}) {
			b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(4+i*8+(op==0x0639 ? 0 : 4));
		}
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false) && vm.startThread(0)>=0);
	vm.update(16); vm.update(16);
	assert(host.started==1 && vm.globalInt(4)==1 && vm.globalInt(8)==7);
	host.op=0;
	vm.update(16);
	assert(host.started==2 && vm.globalInt(12)==7 && vm.globalInt(16)==1);
	host.op=0;
	vm.update(16);
	assert(vm.globalInt(20)==7 && vm.globalInt(24)==7);
	puts("  [PASS] face character and coordinate tasks block a sequence until aligned");
}

static void testNestedSequences() {
	struct NestedHost : MockHost {
		int walks = 0, turns = 0, stays = 0, wanders = 0;
		bool moving = false;
		void taskWalk(int actor, float x, float y, float z, int mode, int command, int timeout) override {
			assert(command == 0x05F5 && timeout == -1);
			assert(actor == 1 && x == 1 && y == 2 && z == 3 && mode == 4);
			++walks; moving = true;
		}
		bool walkingToGoal(int) override { return moving; }
		void setCharHeading(int actor, float angle) override {
			assert(actor == 1 && angle == 45);
			++turns;
		}
		void taskStay(int actor, bool stay) override { assert(actor == 1 && stay); ++stays; }
		void taskWander(int actor) override { assert(actor == 1); ++wanders; }
	} host;
	Builder b;
	auto sequence = [&](int op, int offset) { b.op(op); b.pGlobal(offset); };
	auto progress = [&](int offset) {
		b.op(0x07A4); b.pI8(1); b.pGlobal(offset); b.pGlobal(offset + 4);
		b.op(0x062E); b.pI8(1); b.pI16(0x05F5); b.pGlobal(68);
		b.op(0x0001); b.pI8(0);
	};
	sequence(0x0615, 0);
	b.op(0x05F5); b.pI8(-1); b.pF32(1); b.pF32(2); b.pF32(3); b.pI8(4); b.pI8(-1);
	b.op(0x05D4); b.pI8(-1); b.pF32(45);
	sequence(0x0616, 0);
	sequence(0x0615, 4);
	b.op(0x0618); b.pI8(-1); b.pGlobal(0);
	b.op(0x0638); b.pI8(-1); b.pI8(1);
	b.op(0x07A0); b.pI8(-1); b.pGlobal(0); b.pI8(1); b.pI8(1);
	b.op(0x05DE); b.pI8(-1);
	sequence(0x0616, 4);
	sequence(0x061B, 0);
	b.op(0x0618); b.pI8(1); b.pGlobal(4);
	sequence(0x061B, 4);
	for (int i = 0; i < 7; ++i) progress(8 + i * 8);
	b.op(0x004E);
	const auto deep = b.pos();
	sequence(0x0615, 0);
	b.op(0x05D4); b.pI8(-1); b.pF32(45);
	sequence(0x0616, 0);
	for (int i = 1; i <= 8; ++i) {
		sequence(0x0615, i * 4);
		b.op(0x0618); b.pI8(-1); b.pGlobal((i - 1) * 4);
		sequence(0x0616, i * 4);
	}
	b.op(0x0618); b.pI8(1); b.pGlobal(32); // ninth level rejected
	b.op(0x0618); b.pI8(1); b.pGlobal(28);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	for (int i = 0; i < 32; ++i) {
		assert(vm.startThread(0) >= 0);
		vm.update(16); vm.update(16);
		assert(host.moving && host.walks == i + 1 && host.turns == 2 * i && vm.globalInt(68) == 1);
		host.moving = false;
		for (int j = 0; j < 6; ++j) vm.update(16);
		const int expected[] = {0,0, 0,0, 0,1, 1,-1, 2,1, 3,-1, -1,-1};
		for (int k = 0; k < 14; ++k) assert(vm.globalInt(8 + 4 * k) == expected[k]);
		assert(host.turns == 2 * (i + 1) && host.stays == i + 1 && host.wanders == i + 1 && vm.globalInt(68) == 7);
	}
	assert(vm.startThread(deep) >= 0);
	vm.update(16);
	assert(host.turns == 65 && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	puts("  [PASS] nested progress, shared child lifetime, range, movement and depth limit");
}

static void testSprites() {
	struct SpriteHost : MockHost {
		scm::SpriteCommands queue;
		scm::SpriteCommands* sprites() override { return &queue; }
	} host;
	Builder b;
	auto quad = [&](int slot) {
		b.op(slot < 0 ? 0x038E : 0x038D);
		if (slot >= 0) b.pI8(slot);
		b.pF32(320); b.pF32(240); b.pF32(-64); b.pF32(96);
		b.pI16(270); b.pI8(-1); b.pI8(60); b.pI16(128);
	};
	b.op(0x0390); b.pShortStr("LD_BEAT");
	b.op(0x038F); b.pI8(33); b.pShortStr("UP");
	b.op(0x0390); b.pShortStr("LD_DRV");
	b.op(0x038F); b.pI8(1); b.pShortStr("GOLD");
	b.op(0x03E3); b.pI8(1);
	quad(33); quad(-1); quad(1); quad(0); quad(65); quad(2);
	b.op(0x074B); b.pI8(33); b.pF32(32); b.pF32(44); b.pF32(56); b.pF32(78);
	b.pF32(-90); b.pI8(21); b.pI8(42); b.pI8(63); b.pI8(84);
	b.op(1); b.pI8(0);
	quad(33);
	b.op(0x0390); b.pShortStr("LD_POKE");
	b.op(0x038F); b.pI8(65); b.u8(scm::PARAM_PASCAL_STR); b.u8(8);
	for (char c : std::string("BackCyan")) b.u8(c);
	quad(65); quad(66);
	b.op(1); b.pI8(0);
	b.op(0x0391);
	quad(33);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	auto& q = host.queue;
	assert(!strcmp(q.bindings[32].dictionary, "ld_beat") && !strcmp(q.bindings[0].dictionary, "ld_drv"));
	assert(q.draws[3].angle==-90 && q.draws[3].slot==33 && q.draws[3].colour.r==21 && q.draws[3].colour.a==84);
	assert(q.count == 4 && q.draws[0].slot == 33 && q.draws[1].slot == 0 && q.draws[2].slot == 1);
	const auto& d = q.draws[0];
	assert(d.beforeFade && !q.draws[1].beforeFade && !q.draws[2].beforeFade);
	assert(d.x == 320 && d.y == 240 && d.width == -64 && d.height == 96);
	assert(d.colour.r == 255 && !d.colour.g && d.colour.b == 60 && d.colour.a == 128);
	vm.update(16);
	assert(q.count == 2 && !q.draws[0].beforeFade && q.draws[1].slot == 65);
	auto& cyan = q.bindings[64];
	assert(cyan.preload && !strcmp(cyan.name,"BACKCYAN") && !strcmp(cyan.dictionary,"ld_poke"));
	cyan.preload = cyan.changed = false;
	q.bind(65,"backcyan");
	assert(!cyan.preload && !cyan.changed);
	q.draws[1].pending = true;
	q.begin();
	assert(q.count == 1 && q.draws[0].slot == 65 && q.draws[0].width == -64);
	q.push(0, 0, 0, 10, 10, {255,255,255,255});
	q.push(65, 50, 60, 10, 10, {255,255,255,255});
	assert(q.count == 2 && !q.draws[0].slot && q.draws[1].x == 50);
	q.draws[1].pending = true;
	q.begin();
	q.bind(65,"BACKRED");
	assert(!q.count && cyan.preload);
	q.push(65, 0, 0, 10, 10, {255,255,255,255});
	for (int tick=0; tick<9; ++tick) {
		assert(q.count == 1);
		q.draws[0].pending = true;
		q.begin();
	}
	assert(!q.count);
	vm.update(16);
	assert(!q.count && !q.current[0] && !q.bindings[32].name[0]);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	q.dictionary("../BAD");
	assert(!q.current[0]);
	for (int i = 0; i < 100; ++i) q.push(0, 0, 0, 1, 1, {255,255,255,255});
	assert(q.count == q.Capacity);
	puts("  [PASS] sprite dictionaries, bounds, centred quads, colour, layers and frame reset");
}

static void testRecordings() {
	struct RecHost : MockHost {
		int mask = 0;
		void requestRecording(int path) override { assert(path == 556); mask |= 1; }
		bool recordingLoaded(int path) override { return path == 556 && (mask & 1); }
		void removeRecording(int path) override { assert(path == 556); mask |= 2; }
		void startPlayback(int car, int path, bool loop, bool ai) override {
			assert(car == 3 && path == 556 && !(loop && ai));
			mask |= loop ? 4 : ai ? 8 : 16;
		}
		bool playingRecording(int car) override { return car == 3 && (mask & 16); }
		void pausePlayback(int car, bool pause) override { assert(car == 3); mask |= pause ? 32 : 64; }
		void stopPlayback(int car, bool end) override { assert(car == 3); mask |= end ? 128 : 256; }
		void skipPlayback(int car, float d) override { assert(car == 3 && d == -5); mask |= 512; }
		void playbackSpeed(int car, float s) override { assert(car == 3 && s == .5f); mask |= 1024; }
		void playbackAI(int car) override { assert(car == 3); mask |= 2048; }
		void freezeCar(int car, bool freeze) override { assert(car == 3 && freeze); mask |= 4096; }
		bool failOnce = false;
		void* allocBytes(size_t n) override {
			if (failOnce) { failOnce = false; return nullptr; }
			return malloc(n);
		}
		void freeBytes(void* p) override { free(p); }
	} host;
	Builder b;
	b.op(0x07C0); b.pI16(556);
	b.op(0x07C1); b.pI16(556);
	b.op(1); b.pI8(0);
	for (int op : {0x0705, 0x085E, 0x05EB}) { b.op(op); b.pI8(3); b.pI16(556); }
	b.op(0x060E, true); b.pI8(3);
	b.op(1); b.pI8(0);
	b.op(0x06FD); b.pI8(3); b.pF32(.5f);
	b.op(0x0706); b.pI8(3); b.pF32(-5);
	b.op(0x0519); b.pI8(3); b.pI8(1);
	for (int op : {0x05ED, 0x05EE, 0x099B, 0x06C5, 0x05EC}) { b.op(op); b.pI8(3); }
	b.op(0x0873); b.pI16(556);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	vm.update(16);
	assert(vm.thread(tid)->condResult);
	vm.update(16);
	assert(!vm.thread(tid)->condResult);
	vm.update(16);
	assert(host.mask == 8191 && !vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);

	carrec::Bank bank{};
	const char* path = "nitrofs/data/paths/carrec.img";
	bank.request(1); bank.request(556); bank.request(999);
	for (int i = 0; i < 60; ++i) bank.service(host, path);
	assert(bank.loaded(1) && bank.loaded(556) && !bank.find(999));
	auto& clip = *bank.find(1);
	carrec::Track t{};
	t.start(clip, false, false);
	float p[3], r[3], f[3], v[3];
	t.speed = .5f;
	assert(!t.advance(229));
	t.sample(p, r, f, v);
	assert(fabsf(p[1] - (clip.frames[0].pos[1]+clip.frames[1].pos[1])*.5f) < .0001f);
	t.paused = true;
	assert(!t.advance(500) && t.time == 114.5f);
	t.skip(3);
	assert(t.index > 1);
	t.skip(-10000);
	assert(t.time == 0);
	t.paused = false;
	assert(t.advance(500000) && t.time == t.duration());
	t.start(clip, true, false);
	assert(!t.advance((unsigned)t.duration() + 20) && t.time == 20);
	t.speed = -1;
	assert(!t.advance(30) && t.time == t.duration() - 10);
	bank.remove(host, 1);
	assert(!bank.loaded(1) && clip.frames && clip.users == 1);
	t.stop();
	bank.service(host, path);
	assert(!bank.find(1));
	bank.reset(host);
	assert(!bank.allocated);
	// Late requests must find an earlier directory page without rewinding
	// the in-flight scan. A temporary allocation failure must be recoverable.
	bank.request(824);
	for (int i = 0; i < 4; ++i) bank.service(host, path);
	bank.request(1);
	bank.request(824);
	assert(bank.cursor == 64);
	t.start(*bank.find(824), false, false);
	assert(t.pending == 824 && !t.clip);
	t.paused = true;
	t.speed = 2;
	host.failOnce = true;
	for (int i = 0; i < 70; ++i) bank.service(host, path);
	assert(bank.loaded(1) && bank.loaded(824));
	assert(t.attach(bank.find(824)) && t.paused && t.speed == 2 && !t.pending);
	struct Inputs {
		float steer, gas, brake;
		bool handbrake;
		bool held() const { return false; }
	} inputs{};
	t.controls(inputs);
	assert(inputs.handbrake && !inputs.gas && !inputs.steer && !inputs.brake);
	t.paused = false;
	auto& frame = t.clip->frames[0];
	frame.steering = -10; frame.gas = 231; frame.brake = 50; frame.handbrake = 0;
	t.controls(inputs);
	assert(inputs.steer == -.5f && inputs.gas == -.25f && inputs.brake == .5f && !inputs.handbrake);
	t.stop();
	bank.reset(host);
	bank.request(1);
	t.start(*bank.find(1), false, false);
	bank.remove(host, 1);
	bank.request(2);
	assert(!t.attach(bank.find(2)) && !t.pending && !t.clip);
	bank.reset(host);
	for (int id : {42, 289, 556, 41, 2}) bank.request(id);
	for (int i = 0; i < 130; ++i) {
		bank.service(host, path);
		assert(bank.allocated <= carrec::Bank::Budget);
	}
	assert(bank.loaded(2));
	int blocked = 0, ready = 0, count = 0;
	for (int id : {42, 289, 556, 41}) {
		if (bank.loaded(id)) { ++count; ready = id; }
		else blocked = id;
	}
	assert(count == 3 && bank.find(blocked));
	bank.remove(host, ready);
	for (int i = 0; i < 20; ++i) bank.service(host, path);
	assert(bank.loaded(blocked));
	bank.reset(host);
	assert(!bank.allocated);
	puts("  [PASS] vehicle recordings, deferred playback, controls, memory pressure and release");
}

static void testContacts() {
	using namespace contacts;
	static_assert(sizeof(Log)==128 && scm::ObjectPool::Capacity==16);
	const int p=ped(11), a=car(0), b=car(7);
	Log log{};
	log.record(p,a); log.record(b,p); log.record(-1,b);
	log.object(p,16); log.object(b,16);
	assert(log.hit(a,p) && log.hit(p,b) && !log.hit(a,b) && !log.hit(-1,b));
	log.forget(a);
	assert(!log.hit(p,a) && log.hit(p,b) && log.hitObject(p,16));
	log.forgetObject(16);
	assert(!log.hitObject(p,16) && !log.hitObject(b,16));
	log.forget(p);
	assert(!log.hit(b,p));

	const float axes[3][3]={{1,0,0},{0,1,0},{0,0,1}};
	const float lohi[]={-1,-1,-1,1,1,1}, origin[]={0,0,0};
	const float up[]={0,0,1}, foot[]={0,0,-1.35f}, edge[]={1,0,-1.35f}, gap[]={0,0,-2};
	assert(trapped(foot,up,lohi,lohi+3) && !trapped(edge,up,lohi,lohi+3));
	assert(!trapped(gap,up,lohi,lohi+3) && !trapped(lohi+3,up,lohi,lohi+3));
	const float corner[]={1.3f,1.3f,0}, high[]={0,0,2};
	assert(!capsuleBox(corner,false,origin,axes,lohi,.36f));
	assert(capsuleBox(origin,false,high,axes,lohi,.36f));
	assert(!capsuleBox(origin,true,high,axes,lohi,.36f));
	scm::ObjectPose rotated{};
	rotated.rotate(0,0,45);
	const float narrow[]={.2f,2,.7f}, miss[]={1.5f,1.5f,0};
	assert(!boxes(miss,rotated.basis,narrow,origin,axes,lohi));
	assert(boxes(origin,rotated.basis,narrow,origin,axes,lohi));
	// Near a separating plane, rounding must not depend on argument order.
	uint32_t seed=14;
	auto sample=[&] {
		seed=seed*1664525u+1013904223u;
		return float(seed>>8)*(8.f/16777216.f)-4.f;
	};
	for (int i=0; i<20000; ++i) {
		scm::ObjectPose first{}, second{};
		first.rotate(sample()*40,sample()*40,sample()*40);
		second.rotate(sample()*40,sample()*40,sample()*40);
		const float center[]={sample(),sample(),sample()};
		assert(boxes(center,first.basis,lohi+3,origin,second.basis,lohi)==
		       boxes(origin,second.basis,lohi+3,center,first.basis,lohi));
	}

	struct Host : scm::Host {
		int area=13;
		bool down=false;
		scm::Combat state{};
		bool doesCharExist(int h) override { return h==1 || h==100; }
		bool prone(int h) override { return h==100 && down; }
		int charArea(int h) override { return h==100 ? area : 0; }
		bool getCharPos(int h,float& x,float& y,float& z) override {
			x=y=0; z=h==100 ? 0 : 1.2f; return doesCharExist(h);
		}
		scm::Combat* actorCombat(int h) override { return h==100 ? &state : nullptr; }
		int contactSlot(scm::Parent,int h) override { return h==100 ? ped(11) : Player; }
		bool contactEnabled(scm::Parent,int h) override { return h!=100 || !state.noCollision; }
	} host;
	Builder code;
	auto check=[&](int op) {
		code.op(op); code.pI8(100); code.pI8(1);
		code.op(1); code.pI8(0);
	};
	check(0x0A1B); check(0x0A1B); check(0x0A1B); check(0x0A1B);
	code.op(0x0619); code.pI8(100); code.pI8(0);
	check(0x0A1B);
	code.op(0x0619); code.pI8(100); code.pI8(1);
	check(0x023B); check(0x0179); check(0x023B); check(0x0179);
	code.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(code.buf.data(),code.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0 && host.createObject(-2,.95f,0,1)==1);
	auto tick=[&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	assert(tick());
	host.down=true;
	assert(!tick());
	recent.record(Player,p);
	assert(tick());
	host.area=5;
	assert(!tick());
	host.area=13;
	assert(!tick() && !recent.hit(Player,p));
	host.down=false;
	assert(!tick());
	host.objects.get(1)->scale=2;
	assert(tick());
	host.state.ignoredObject=1;
	recent.object(p,1);
	assert(!tick());
	host.state.ignoredObject=0;
	host.setObjectPos(1,50,0,1);
	assert(!tick() && !recent.hitObject(p,1));
	puts("  [PASS] collision contacts, posture, area 13, rotated boxes, scale and slot reuse");
}

static void testAreaCommands() {
	struct AreaHost : MockHost {
		int ped=0, car=0, changes=0;
		void setCharArea(int actor,int area) override {
			assert(actor==100);
			ped=area;
			++changes;
		}
		void carArea(int id,int area) override {
			assert(id==3);
			car=area;
			++changes;
		}
		int charArea(int actor) override { assert(actor==100); return ped; }
	} host;
	Builder b;
	auto change=[&](int op,int id,int level) {
		b.op(op); b.pI8(id); b.pI8(level);
	};
	for (int level:{5,13,18,0}) {
		change(0x0860,100,level);
		change(0x0840,3,level);
		change(0x0860,100,-1);
		change(0x0840,3,19);
		change(0x0860,0,4);
		change(0x0840,-1,4);
		b.op(0x09E8); b.pI8(100); b.pGlobal(0);
		b.op(1); b.pI8(0);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	scm::ScriptRadar radar;
	for (int level:{5,13,18,0}) {
		vm.update(16);
		assert(vm.globalInt(0)==level && host.ped==level && host.car==level);
		for (auto type:{scm::ScriptRadar::Car,scm::ScriptRadar::Char}) {
			const auto* m=radar.get(radar.add(type,3,1,2,3,level));
			assert(m);
			for (int active:{0,5,13,18}) {
				radar.area=active;
				assert(radar.visible(*m)==(level==13 || level==active));
			}
		}
	}
	assert(host.changes==8 && world::shareArea(13,5) && world::shareArea(5,13));
	assert(!world::shareArea(-1,13) && !world::shareArea(5,0));
	puts("  [PASS] character and vehicle area changes, invalid IDs and shared radar visibility");
}

static void testEntryCommands() {
	struct DoorHost : MockHost {
		int area = 0, calls = 0;
		void setCharArea(int actor, int id) override { assert(actor == 101); area = id; }
		int charArea(int actor) override { assert(actor == 101); return area; }
		void useEntry(int actor, float x, float y, float radius) override {
			assert(actor == 101 && x == 7 && y == -9 && radius == 2);
			area = 5;
		}
		void usedEntry(int actor, char* name, float* pos) override {
			assert(actor == 101);
			memcpy(name, "ABCDEFGH", 8);
			pos[0] = 7; pos[1] = -9; pos[2] = 3; pos[3] = 90;
		}
		void disableEntries(bool state) override { assert(state); ++calls; }
		void namedEntryFlag(const char* name, int mask, bool state) override {
			assert(!strcmp(name, "BAR1") && mask == 256 && !state); ++calls;
		}
		void closestEntryFlag(float x, float y, float r, int mask, bool state) override {
			assert(x == 7 && y == -9 && r == 2 && mask == 16384 && state); ++calls;
		}
	} host;
	Builder b;
	b.op(0x0860); b.pI8(101); b.pI8(3);
	b.op(0x09E8); b.pI8(101); b.pGlobal(0);
	b.op(0x08AD); b.pI8(0); b.pF32(7); b.pF32(-9); b.pF32(2);
	b.op(0x094C); b.pI8(-1);
	for (int i = 32; i < 48; i += 4) b.pGlobal(i);
	b.op(0x08AD); b.pI8(101); b.pF32(7); b.pF32(-9); b.pF32(2);
	b.op(0x09E8); b.pI8(101); b.pGlobal(4);
	b.op(0x094B); b.pI8(101); b.u8(scm::PARAM_GLOBAL_SHORT_STR); b.u16(8);
	b.op(0x094C); b.pI8(101);
	for (int i = 16; i < 32; i += 4) b.pGlobal(i);
	b.op(0x08E7); b.pI8(1);
	b.op(0x098E); b.pShortStr("BAR1"); b.pI16(256); b.pI8(0);
	b.op(0x09B4); b.pF32(7); b.pF32(-9); b.pF32(2); b.pI16(16384); b.pI8(1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	for (int i = 32; i < 48; i += 4) assert(vm.globalFloat(i) == 0);
	assert(host.calls == 3 && vm.globalInt(0) == 3 && vm.globalInt(4) == 5);
	assert(vm.globalInt(8) == 0x44434241 && vm.globalInt(12) == 0x48474645);
	assert(vm.globalFloat(16) == 7 && vm.globalFloat(20) == -9 &&
	       vm.globalFloat(24) == 3 && vm.globalFloat(28) == 90);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] interior IDs, entrance name, coordinates, heading and marker switches");
}

static void testGangLifecycle() {
	struct GangHost : MockHost {
		bool hidden = false, warp = false;
		scm::EntityRules rules{};
		int released = 0;
		float totalRespect() override { return 330.f; }
		void hideGang(bool hide) override { hidden = hide; }
		void setGroupWarp(float x, float y, float radius, bool state) override {
			assert(x == 12 && y == -34 && radius == 8);
			warp = state;
		}
		void setCharRules(int actor, uint16_t mask, uint16_t value) override {
			assert(actor == 106 && mask == scm::EntityRules::NeverLeave);
			rules.set(mask, value);
		}
		bool canDismiss(int actor) override {
			return actor == 105 || (actor == 106 && !rules.flags);
		}
		void releaseChar(int actor) override { assert(actor == 105); ++released; }
	} host;
	Builder b;
	auto warp = [&](int enabled) {
		b.op(0x0864); b.pF32(12); b.pF32(-34); b.pF32(8); b.pI8(enabled);
	};
	b.op(0x0956); b.pGlobal(0);
	b.op(0x08F4); b.pI8(2);
	b.op(0x0956); b.pGlobal(4);
	b.op(0x06F0); b.pI8(0); b.pF32(35);
	b.op(0x087F); b.pI8(106); b.pI8(1);
	b.op(0x09DD); b.pI8(1);
	b.op(0x09DD); b.pI8(1);
	b.op(0x08F5); warp(1);
	b.op(1); b.pI8(0);
	b.op(0x087F); b.pI8(106); b.pI8(0);
	b.op(0x06F0); b.pI8(0); b.pF32(-1);
	b.op(0x08F6); warp(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	auto& groups = vm.groups();
	assert(groups.recruitLimit(0) == 0 && groups.recruitLimit(9.99f) == 0 && groups.recruitLimit(10) == 2 &&
	       groups.recruitLimit(59) == 2 && groups.recruitLimit(60) == 3 &&
	       groups.recruitLimit(160) == 4 && groups.recruitLimit(330) == 5 && groups.recruitLimit(540) == 6 &&
	       groups.recruitLimit(800) == 7);
	for (int i = 100; i <= 106; ++i) assert(groups.assign(0, i, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	const auto& group = groups.entries[0];
	assert(host.hidden && host.warp && host.released == 1 && group.size() == 6);
	assert(group.slot(105) < 0 && group.slot(106) == 6 && group.separation == 35);
	assert(vm.globalInt(0) == 5 && vm.globalInt(4) == 2);
	vm.update(16);
	assert(!host.hidden && !host.warp && !host.rules.flags && !group.separation);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] gang visibility, recruitment tiers, protected members, range and entrance flags");
}

static void testGroupOrders() {
	struct OrdersHost : MockHost {
		scm::EntityRules rules{};
		void setCharRules(int actor, uint16_t mask, uint16_t value) override {
			assert(actor == 100 && mask == scm::EntityRules::IgnoreOrders);
			rules.set(mask, value);
		}
	} host;
	Builder b;
	auto command = [&](int op, int handle, int on) { b.op(op); b.pI8(handle); b.pI8(on); };
	auto wait = [&]() { b.op(1); b.pI8(0); };
	command(0x0940, 0, 0);
	command(0x07CB, 100, 0);
	command(0x0A31, 0, 1); wait();
	command(0x0940, 0, 1);
	command(0x07CB, 100, 1);
	command(0x0A20, 1, 1);
	command(0x0A31, 1, 0); wait();
	command(0x0A20, 1, 0);
	command(0x0940, -1, 0); wait();
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	auto& g = vm.groups();
	assert(!g.toggleWait() && g.assign(0, 100, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(g.entries[0].noBoarding && g.waiting && !g.toggleWait());
	assert(g.shouldWait(true) && g.shouldWait(false));
	assert(host.rules.flags == scm::EntityRules::IgnoreOrders);
	vm.update(16);
	assert(!g.entries[0].noBoarding && !g.waiting && !g.toggleWait() && !host.rules.flags);
	vm.update(16);
	assert(!g.entries[0].noBoarding && g.toggleWait() && g.waiting);
	assert(!g.shouldWait(true) && g.shouldWait(false));
	g.detach(100);
	assert(!g.waiting && !g.entries[0].size());
	assert(g.assign(0,100,false) && g.toggleWait());
	vm.update(16);
	assert(!g.waiting && g.order == scm::Groups::Manual && !vm.stats().stubbedOpcodes);
	puts("  [PASS] wait, follow, boarding lock and individual group orders");
}

static void testGroups() {
	using A = scm::Attitudes;
	scm::Relationships defaults{};
	A actor{};
	assert(defaults.changeActor(actor, 4, 0, A::Hate, false));
	assert(actor.get(0) == A::Hate && defaults.get(4, 0) == A::Neutral);
	assert(!defaults.changeActor(actor, 4, 0, A::Hate, false));
	assert(defaults.changeActor(actor, 4, 0, A::Like, false));
	assert(!defaults.changeActor(actor, 4, 0, A::Hate, true));
	assert(actor.get(0) == A::Like && actor.get(1) == A::Inherit);
	assert(defaults.changeActor(actor, 4, 31, A::Respect, false));
	assert(defaults.changeActor(actor, 4, -1, A::Respect, true));
	assert(actor.get(4) == A::Neutral && actor.get(31) == A::Neutral && actor.get(0) == A::Like);
	assert(!defaults.changeActor(actor, 4, 32, A::Hate, false));
	assert(!defaults.changeActor(actor, 4, -1, A::Hate, false));
	scm::Groups groups;
	const int first = groups.create(), second = groups.create();
	assert(first == 1 && second == 2 && groups.create() == 3 && groups.create() == -1);
	for (int i = 0; i < 7; ++i) assert(groups.assign(first, 100 + i, false));
	assert(groups.assign(second, 107, true));
	assert(!groups.assign(first, 107, false) && groups.find(second)->leader == 107);
	assert(groups.assign(first, 105, false) && groups.find(first)->size() == 7);
	assert(groups.assign(second, 100, false) && groups.find(first)->members[0] == 0);
	assert(!groups.assign(0, 101, true) && !groups.assign(-1, 101, false));
	assert(!groups.find(-1) && !groups.find(4));
	struct GroupHost : MockHost {
		bool doesCharExist(int id) override { return id >= 100 && id <= 102; }
		int changes = 0;
		void changeAttitude(int actor, int value, int to, bool clear) override {
			assert(actor == 101 && value == A::Hate && to == (changes == 2 ? -1 : 0));
			assert(clear == (changes > 0));
			++changes;
		}
	} host;
	Builder b;
	auto wait = [&]() { b.op(1); b.pI8(0); };
	auto relation = [&](int op, int from, int to) {
		b.op(op); b.pI8(A::Hate); b.pI8(from); b.pI8(to);
	};
	b.op(0x07AF); b.pI8(0); b.pGlobal(0);
	b.op(0x07B4); b.pI8(0); b.pI8(0);
	b.op(0x08F4); b.pI8(2);
	b.op(0x062F); b.pI8(0); b.pGlobal(4);
	b.op(0x0630); b.pGlobal(4); b.pI8(100);
	b.op(0x0631); b.pGlobal(4); b.pI8(101);
	b.op(0x0631); b.pGlobal(4); b.pI8(103); // invalid actor
	b.op(0x07F6); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	b.op(0x092B); b.pGlobal(4); b.pI8(0); b.pGlobal(16);
	b.op(0x06EF); b.pI8(100); b.pGlobal(4); wait();
	b.op(0x06EE); b.pI8(101); b.pGlobal(4); wait();
	b.op(0x06C9); b.pI8(101);
	b.op(0x092B); b.pGlobal(4); b.pI8(0); b.pGlobal(20);
	b.op(0x0631); b.pGlobal(0); b.pI8(102); // script assignment bypasses recruitment lock
	b.op(0x0632); b.pGlobal(4);
	b.op(0x07FD, true); b.pGlobal(4); wait();
	b.op(0x009B); b.pI8(102);
	relation(0x0746, 24, 25); relation(0x07E8, 24, 25); wait();
	relation(0x0747, 24, 25); relation(0x07E8, 24, 25); wait();
	for (int op : {0x077A, 0x077B, 0x077C}) {
		b.op(op); b.pI8(101); b.pI8(A::Hate);
		if (op != 0x077C) b.pI8(0);
	}
	b.op(0x08F4); b.pI8(99);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	int tid = vm.startThread(0);
	assert(tid >= 0);
	auto check = [&](bool value) {
		vm.update(16);
		assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult == value);
	};
	check(true);
	assert(vm.globalInt(0) == 0 && vm.globalInt(4) == 1);
	assert(vm.globalInt(8) == 1 && vm.globalInt(12) == 1 && vm.globalInt(16) == 101);
	assert(!vm.groups().recruitment && vm.groups().limit == 2);
	check(true);
	check(true);
	assert(vm.globalInt(20) == -1 && vm.groups().find(0)->slot(102) == 0);
	check(true);
	assert(!vm.groups().find(0)->size());
	assert(vm.relationships().get(25, 24) != A::Hate);
	check(false);
	vm.update(16);
	assert(host.changes == 3 && vm.groups().limit == 7 && !vm.stats().stubbedOpcodes);
	vm.stopAllThreads();
	assert(vm.groups().recruitment && vm.groups().find(0)->leader == 1);
	puts("  [PASS] group membership, capacity, recruitment and directional relationships");
}

static void testIntroCommands() {
	struct IntroHost : MockHost {
		bool pending = false, ready = false;
		int calls = 0, entries = 0;
		void loadSpecialCharacter(int slot, const char* name) override {
			assert(slot == 10 && !strcmp(name, "RYDER2"));
			pending = true;
		}
		bool specialLoaded(int slot) override { return slot == 10 && pending && ready; }
		void unloadSpecialCharacter(int slot) override { assert(slot == 10); pending = false; }
		void boardCar(int actor, int car, int timeout, int seat, int mode) override {
			assert(actor == 100 && car == 3 && timeout == 10);
			assert(seat == (entries ? -2 : 0) && mode == (entries ? 0 : 4));
			++entries;
		}
		void setAnimGroup(int h, const char* s) override { assert(h == 100 && !strcmp(s, "FATMAN")); ++calls; }
		void setRadioChannel(int n) override { assert(n == 5); ++calls; }
		void setFriendlyBlip(int h, bool on) override { assert(h == 2 && on); ++calls; }
		void setMaxHealth(int h, int hp) override { assert(h == 100 && hp == 250); ++calls; }
		void setCarRules(int h, uint16_t mask, uint16_t bits) override {
			assert(h == 3 && mask == scm::EntityRules::HideDamage && bits == mask);
			++calls;
		}
		void loadSceneInDirection(float x, float y, float z, float a) override {
			assert(x == 1 && y == -2 && z == 3 && a == 32); ++calls;
		}
	} host;
	Builder b;
	auto query = [&](bool negate) {
		b.op(0x023D, negate); b.pI8(10); b.op(1); b.pI8(0);
	};
	b.op(0x023C); b.pI8(10); b.pShortStr("RYDER2");
	query(false); query(false);
	b.op(0x0245); b.pI8(100); b.u8(scm::PARAM_PASCAL_STR); b.u8(6);
	for (char c : std::string("FATMAN")) b.u8(c);
	b.op(0x07A1); b.pI8(4);
	b.op(0x05CA); b.pI8(100); b.pI8(3); b.pI8(10); b.pI8(0);
	b.op(0x05CB); b.pI8(100); b.pI8(3); b.pI8(10);
	b.op(0x041E); b.pI8(5);
	b.op(0x07E0); b.pI8(2); b.pI8(1);
	b.op(0x0852); b.pI8(3); b.pI8(0);
	b.op(0x08AF); b.pI8(100); b.pI16(250);
	b.op(0x09D2); b.pI8(0);
	b.op(0x0A0B); b.pF32(1); b.pF32(-2); b.pF32(3); b.pF32(32);
	b.op(0x0296); b.pI8(10); query(false); query(true);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	vm.update(16);
	assert(host.pending && !vm.thread(tid)->condResult);
	host.ready = true;
	vm.update(16);
	assert(vm.thread(tid)->condResult);
	vm.update(16);
	assert(!host.pending && !vm.thread(tid)->condResult && !vm.rules().ambientCrime);
	assert(host.calls == 6 && host.entries == 2);
	vm.update(16);
	assert(vm.thread(tid)->condResult && !vm.stats().stubbedOpcodes);
	vm.stopAllThreads();
	assert(vm.rules().ambientCrime);
}

static void testTraffic() {
	using R = scm::EntityRules;
	struct TrafficHost : MockHost {
		R ped{}, car{};
		float cruise = -1;
		int style = -1;
		void setCruiseSpeed(int h, float v) override { assert(h == 2); cruise = v; }
		void setDrivingStyle(int h, int v) override { assert(h == 2); style = v; }
		bool emergencyVehicle(int h) override { return h == 2; }
		void setCharRules(int h, uint16_t mask, uint16_t bits) override {
			assert(h == 100); ped.set(mask, bits);
		}
		void setCarRules(int h, uint16_t mask, uint16_t bits) override {
			assert(h == 2); car.set(mask, bits);
		}
	} host;
	Builder b;
	auto region = [&](int op, float extent) {
		b.op(op);
		for (int i = 0; i < 3; ++i) b.pF32(extent);
		for (int i = 0; i < 3; ++i) b.pF32(-extent);
	};
	b.op(0x00AD); b.pI8(2); b.pF32(6.5f);
	b.op(0x00AE); b.pI8(2); b.pI8(5);
	b.op(0x06D0); b.pI8(0);
	b.op(0x0732); b.pI16(400);
	b.op(0x0732); b.pI16(611);
	b.op(0x03ED); b.pI8(2); b.pI8(1);
	b.op(0x0526); b.pI8(100); b.pI8(1);
	b.op(0x09F6); b.pI8(100); b.pI8(0);
	region(0x01E8, 12); region(0x022B, 8);
	b.op(0x0975); b.pI8(2);
	b.op(1); b.pI8(0);
	b.op(0x0733); b.pI16(400);
	region(0x01E7, 6); region(0x022A, 5);
	b.op(1); b.pI8(0);
	b.op(0x0734);
	region(0x091D, 3); region(0x091E, 3);
	b.op(1); b.pI8(0);
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int id = vm.startThread(0);
	assert(id >= 0);
	const auto& rules = vm.rules().traffic;
	auto flags = [&](int x, bool cars, int original = 0) {
		peddata::PathNode n{};
		n.x = x; n.pad = original;
		rules.paths.apply(n, cars);
		return n.flags;
	};
	vm.update(16);
	assert(host.cruise == 6.5f && host.style == 5 && vm.thread(id)->condResult);
	assert(host.car.flags == R::NoRolloverDamage && host.ped.flags == (R::StayWhenJacked | R::StayOverturned));
	assert(!rules.emergency && rules.blocked(400) && rules.blocked(611) && !rules.blocked(612));
	assert(rules.emergencyModel(407) && rules.emergencyModel(596) && !rules.emergencyModel(492));
	assert(flags(96, true) == 1 && !flags(97, true) && flags(-64, false) == 2 && !flags(65, false));
	vm.update(16);
	assert(!rules.blocked(400) && rules.blocked(611));
	assert(flags(0, true, 7) == 6 && flags(0, false, 7) == 5);
	assert(flags(49, true) == 1 && flags(41, false) == 2);
	vm.update(16);
	assert(!rules.blocked(611));
	assert(flags(0, true, 7) == 7 && flags(0, false, 7) == 7);
	assert(!flags(25, true, 1) && !flags(25, false, 2));
	const auto revision = rules.paths.revision;
	vm.update(16);
	assert(rules.emergency && !rules.paths.count && rules.paths.revision != revision);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	using Paths=scm::PathSwitches;
	Paths paths{};
	for (int i=-20;i<20;++i) {
		const float box[]={float(i),1,1,float(i+1),-1,-1};
		paths.change(true,Paths::Closed,box);
		paths.change(false,Paths::Open,box);
	}
	assert(paths.count==2);
	const float inner[]={1,1,1,-1,-1,-1};
	paths.change(true,Paths::Original,inner);
	assert(paths.count==3);
	const auto rev=paths.revision;
	paths.change(true,Paths::Original,inner);
	assert(paths.revision==rev);
	peddata::PathNode n{};
	n.pad=2;
	paths.apply(n,true); assert(n.flags==2);
	n.x=-9;
	paths.apply(n,true); assert(n.flags==3);
	paths.apply(n,false); assert(n.flags==0);
	puts("  [PASS] driving commands, occupants, suppression and overlapping traffic switches");
}

// Isolate group membership from the DS file reader. Use distinct DVEH
// indices for the last ordinary group and the first and last gang groups.
namespace peddata {
int carGroupSize(int group) { return group==17 || group==18 || group==27 ? 2 : 0; }
int carGroupMember(int group,int k) { return k ? group+50 : 42; }
}

static void testLoadedCarSelection() {
	peddata::Zone zone{};
	peddata::PopRow row{};
	assert(!peddata::carInZone(42,zone,row));
	row.group[17]=1;
	assert(peddata::carInZone(67,zone,row) && !peddata::carInZone(68,zone,row));
	row.group[17]=0;
	zone.gang[0]=1;
	zone.gang[9]=2;
	assert(!peddata::carInZone(67,zone,row) && peddata::carInZone(68,zone,row));
	assert(peddata::carInZone(77,zone,row) && !peddata::carInZone(-1,zone,row));

	scm::TrafficRules traffic;
	scm::LoadedCarChoices choices(true);
	int cls=42, draws=0;
	auto first = [&] { ++draws; return 0u; };
	for (int excluded : {-1,3,4,5,6,7,9,10,11}) choices.add(400,excluded,10,false);
	choices.add(401,1,0,false);
	assert(choices.pick(traffic,first,cls)==-1 && cls==-1 && draws==0);
	choices.add(400,0,1,false);
	choices.add(400,0,7,false); // one entry per model
	choices.add(492,1,3,false);
	choices.add(405,2,2,true);
	choices.add(522,8,2,false);
	assert(choices.total==8 && choices.count==4);
	auto pick = [&](unsigned ticket) { return choices.pick(traffic,[=]{ return ticket<<12; },cls); };
	assert(pick(1)==400 && cls==0);
	assert(pick(2)==492 && cls==1);
	assert(pick(4)==492 && cls==1);
	assert(pick(5)==-1 && cls==-1);
	assert(pick(7)==522 && cls==8);
	traffic.suppress(400,true);
	assert(choices.pick(traffic,first,cls)==-1 && cls==-1 && draws==10);
	draws=0;
	auto retry = [&] { ++draws; return draws<9 ? 0u : draws==9 ? 5u<<12 : 32767u; };
	assert(choices.pick(traffic,retry,cls)==522 && cls==8 && draws==10);

	struct Host final : scm::Host {
		void loadedCars(scm::LoadedCarChoices& pool) override { pool.add(492,1,10,false); }
	} host;
	Builder b;
	for (int op : {0x0732,0x0733}) {
		b.op(op); b.pI16(492);
		b.op(0x09B2); b.pI8(1); b.pGlobal(0); b.pGlobal(4);
		b.op(0x0099); b.pGlobal(8);
		b.op(1); b.pI8(0);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	uint32_t rng=0x12345678u;
	auto advance = [&] { rng=rng*1664525u+1013904223u; return int((rng>>16)&32767); };
	vm.update(16);
	for (int i=0;i<10;++i) advance();
	assert(vm.globalInt(0)==-1 && vm.globalInt(4)==-1 && vm.globalInt(8)==advance());
	vm.update(16);
	advance();
	assert(vm.globalInt(0)==492 && vm.globalInt(4)==1 && vm.globalInt(8)==advance());
	puts("  [PASS] 09B2 weighted draws, phase-out, suppression, retry limit and VM RNG");
}

static void testStreamingRequests() {
	struct Host final : scm::Host {
		int started=0, released=0, busy=0;
		int modelRequestKey(int id) override { return id==-213 ? 492 : id; }
		bool ready=false, fail=false;
		int requestModel(int id) override {
			if (id==999) return ModelMissing;
			if (busy>0) { --busy; return ModelBusy; }
			++started;
			return id+1000;
		}
		ModelState modelState(int id,int handle) override {
			assert(handle==id+1000);
			return fail ? Failed : ready ? Ready : Pending;
		}
		bool modelDefined(int id) override { return id==492 || id==-17; }
		bool modelResident(int id) override { return ready && id!=999; }
		bool modelInArchive(int id) override { return id!=999; }
		void releaseModel(int id,int handle) override {
			assert(handle==id+1000);
			++released;
		}
	} host;
	Builder b;
	auto model=[&](int op,int id) { b.op(op); b.pI16(id); };
	auto wait=[&] { b.op(1); b.pI8(0); };
	auto mark=[&](int offset) { b.op(4); b.pGlobal(offset); b.pI8(1); };
	model(0x0247,492); model(0x0247,492);
	model(0x0248,492); wait();
	b.op(0x038B); mark(0);
	model(0x0248,492); wait();
	model(0x0249,-213); b.op(0x004E);
	const auto second=b.pos();
	model(0x0247,-213); model(0x07DE,492); wait();
	mark(4); model(0x0488,492); wait();
	b.op(0x038B); wait(); wait();
	b.op(0x004E);
	const auto single=b.pos();
	model(0x0247,-17); b.op(0x038B); mark(8); model(0x0248,-17); wait();
	b.op(0x00D8); wait(); b.op(0x004E);
	const auto missing=b.pos();
	model(0x0247,999); b.op(0x038B); mark(12); model(0x0248,999); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	auto reset=[&] { assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false)); };
	reset();
	int a=vm.startThread(0), c=vm.startThread(second);
	assert(a>=0 && c>=0);
	vm.update(16);
	assert(!vm.thread(a)->condResult && vm.thread(c)->condResult);
	vm.update(16);
	assert(!vm.globalInt(0) && vm.globalInt(4) && vm.thread(c)->condResult && !host.ready);
	assert(host.started==1 && !host.released);
	host.ready=true;
	vm.update(16);
	assert(vm.globalInt(0) && vm.thread(a)->condResult);
	vm.update(16);
	assert(!host.released);
	vm.update(16);
	assert(host.released==1);
	reset();
	host.busy=2;
	a=vm.startThread(single,0,"mission",true);
	for (int n=0;n<3;++n) vm.update(16);
	assert(!vm.globalInt(8));
	vm.update(16);
	assert(vm.globalInt(8) && vm.thread(a)->condResult && host.started==2);
	vm.update(16);
	assert(host.released==2);
	reset();
	host.ready=false;
	a=vm.startThread(missing);
	vm.update(16); vm.update(16);
	assert(vm.globalInt(12) && !vm.thread(a)->condResult && host.released==2);
	reset();
	host.fail=true;
	a=vm.startThread(single);
	vm.update(16); vm.update(16);
	assert(vm.globalInt(8) && !vm.thread(a)->condResult && host.released==3);
	reset();
	host.fail=false;
	a=vm.startThread(single);
	for (int n=0;n<181;++n) vm.update(16);
	assert(vm.globalInt(8) && !vm.thread(a)->condResult && host.released==4);
	reset();
	assert(vm.startThread(single)>=0);
	vm.update(16); vm.update(16);
	vm.stopAllThreads();
	assert(host.released==5 && host.started==5);
	puts("  [PASS] model streaming, shared requests, cooperative wait, pool pressure and cleanup");
}

static void testModelQueries() {
	struct ModelHost : scm::Host {
		bool modelDefined(int model) override { return model == 492 || model == -17 || model == 320; }
		bool modelInArchive(int model) override { return model == 492 || model == -17; }
		bool modelResident(int model) override { return model == 492; }
		uint8_t vehicleType(int model) override {
			switch (model) {
			case 492: return vehdata::VEH_CAR;
			case 430: return vehdata::VEH_BOAT;
			case 460: return vehdata::VEH_PLANE;
			case 425: return vehdata::VEH_HELI;
			case 481: return vehdata::VEH_BMX;
			default: return vehdata::VEH_UNKNOWN;
			}
		}
		void loadedCars(scm::LoadedCarChoices& pool) override { pool.add(425,-1,5,false); }
	} host;
	const int prop = host.createObject(-17, 0, 0, 0);
	Builder b;
	auto check = [&](int op, int id, bool invert = false) {
		b.op(op, invert); b.pI16(id);
		if (op == 0x09CC) b.pI16(-17);
		b.op(1); b.pI8(0);
	};
	// Registered without a packed file, then packed without residency.
	check(0x0488,320); check(0x07DE,320); check(0x0248,320);
	check(0x07DE,-17); check(0x0488,-17); check(0x0248,-17);
	check(0x0488,492); check(0x0248,492); check(0x0488,999); check(0x0488,999,true);
	check(0x081E, 430); check(0x081E, 460); check(0x081F, 460); check(0x0820, 425);
	check(0x0A01, 492); check(0x0A01, 481); check(0x0A01, -1, true);
	check(0x09CC, prop); check(0x09CC, prop);
	b.op(0x09B2); b.pI8(0); b.pGlobal(0); b.pGlobal(4);
	b.op(0x09B2); b.pI8(1); b.pGlobal(8); b.pGlobal(12);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	for (bool expected : {true,false,false, true,true,false, true,true,false,true,
	                      true,false,true,true, true,false,true, true}) {
		vm.update(16);
		assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult == expected);
	}
	host.deleteObject(prop);
	vm.update(16);
	assert(!vm.thread(tid)->condResult);
	vm.update(16);
	assert(vm.globalInt(0) == 425 && vm.globalInt(4) == -1);
	assert(vm.globalInt(8) == -1 && vm.globalInt(12) == -1);
}

static void testParkedCarRules() {
	struct Host final : scm::Host {
		bool owned = false, siren = false, visible = true, suspended = false;
		void setGeneratorOwned(int id, bool on) override { assert(id == 4); owned = on; }
		void switchCarSiren(int id, bool on) override { assert(id == 2); siren = on; }
		void setCarVisible(int id, bool on) override { assert(id == 2); visible = on; }
		bool carOnScreen(int id) override { return id == 2 && visible; }
		void suspendWanted() override { suspended = true; }
	} host;
	Builder b;
	auto toggle = [&](int op, int id, int on) { b.op(op); b.pI8(id); b.pI8(on); };
	auto check = [&](int id) {
		b.op(0x02CA); b.pI8(id);
		b.op(0x0001); b.pI8(0);
	};
	toggle(0x0A17, 4, 1); toggle(0x0397, 2, 1); toggle(0x0338, 2, 0); check(2);
	b.op(0x09D4);
	toggle(0x0A17, 4, 0); toggle(0x0397, 2, 0); toggle(0x0338, 2, 1); check(2);
	check(-1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	vm.update(16);
	assert(!vm.thread(tid)->condResult && host.owned && host.siren && !host.suspended);
	vm.update(16);
	assert(vm.thread(tid)->condResult && !host.owned && !host.siren && host.suspended);
	vm.update(16);
	assert(!vm.thread(tid)->condResult && !vm.thread(tid)->faulted);
}

static void testVehicleSearchCommands() {
	struct SearchHost : MockHost {
		int claims=0,parks=0,queries=0;
		int randomCar(const scm::CarSearch& q,uint32_t,bool claim) override {
			++queries;
			const float pos[]={4,3,5};
			if (!q.matches(400,pos)) return -1;
			if (claim) claimCar(7);
			return 7;
		}
		void claimCar(int h) override { assert(h==7); ++claims; }
		void parkingNode(scm::ParkingSearch& box) override {
			box.consider(1,1,1);
			box.consider(5,6,5);
			box.consider(5,5,11);
		}
		void parkRandomCar(const scm::CarGenerator& g) override {
			assert(g.x==4 && g.y==3 && g.z==5 && g.heading==90);
			assert(g.modelId==-1 && g.prim==-1 && g.sec==-1);
			++parks;
		}
		scm::VehicleInfo carInfo(int h) override {
			scm::VehicleInfo c;
			if (h==7) { c.model=400; c.carClass=5; c.modelFlags=8; c.handlingFlags=0x02000000; }
			if (h==8) { c.model=411; c.carClass=2; c.handlingFlags=0x04000000; }
			return c;
		}
		int modelValue(int id) override { return id==400 ? 25000 : 0; }
	} host;
	Builder b;
	auto vec=[&](float x,float y,float z) { b.pF32(x); b.pF32(y); b.pF32(z); };
	auto area=[&](int op,int model,int out) {
		b.op(op); vec(4,3,-1); b.pF32(-2); b.pI16(model); b.pGlobal(out);
	};
	area(0x053E,400,0); area(0x053E,411,4);
	b.op(0x073E); vec(1,3,1); b.pF32(5); b.pI8(-1); b.pGlobal(8);
	b.op(0x073E); vec(1,3,1); b.pF32(4); b.pI8(-1); b.pGlobal(12);
	b.op(0x073E); vec(4,3,5); b.pF32(-1); b.pI8(-1); b.pGlobal(16);
	for (int sign:{1,-1}) {
		b.op(0x09C0); vec(0,0,6); b.pF32(0); b.pF32(3*sign); b.pI16(400); b.pGlobal(sign>0 ? 20 : 24);
	}
	b.op(1); b.pI8(0);
	b.op(0x0763); b.pGlobal(0);
	area(0x0327,400,28);
	b.op(0x03C5); vec(4,3,5); b.pF32(90);
	b.op(0x0810); vec(10,10,10); vec(0,0,0);
	for (int i=32;i<=40;i+=4) b.pGlobal(i);
	b.op(0x08EC); b.pI8(7); b.pGlobal(44);
	b.op(0x08EC); b.pI8(99); b.pGlobal(48);
	b.op(0x09E1); b.pI16(400); b.pGlobal(52);
	auto check=[&](int op,int h,int offset) {
		b.op(op); b.pI8(h);
		b.op(0x004D); const auto skip=b.pos()+1; b.pI32(0);
		b.op(0x0004); b.pGlobal(offset); b.pI8(1);
		b.patchI32(skip,b.pos());
	};
	check(0x0969,7,56); check(0x096E,7,60); check(0x096F,7,64);
	check(0x0969,8,68); check(0x096E,8,72); check(0x096F,8,76);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(!host.claims && host.queries==6);
	assert(vm.globalInt(0)==7 && vm.globalInt(4)==-1 && vm.globalInt(8)==7);
	assert(vm.globalInt(12)==-1 && vm.globalInt(16)==-1);
	assert(vm.globalInt(20)==7 && vm.globalInt(24)==-1);
	vm.update(16);
	assert(host.claims==2 && host.parks==1 && vm.globalInt(28)==7);
	assert(vm.globalFloat(32)==5 && vm.globalFloat(36)==6 && vm.globalFloat(40)==5);
	assert(vm.globalInt(44)==5 && vm.globalInt(48)==-1 && vm.globalInt(52)==25000);
	assert(vm.globalInt(56) && vm.globalInt(60) && !vm.globalInt(64));
	assert(!vm.globalInt(68) && !vm.globalInt(72) && vm.globalInt(76));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] Vehicle searches, ownership requests, parking and handling flags");
}

static void testCarGenerators() {
	struct GenHost final : scm::Host {
		scm::CarGenerator specs[2]{};
		int count = 0, activated = 0;
		int createCarGenerator(const scm::CarGenerator& spec) override {
			assert(count < 2);
			specs[count++] = spec;
			return count;
		}
		void switchCarGenerator(int handle, int amount) override {
			assert(handle == 1 && amount == 101);
			activated = handle;
		}
	} host;
	Builder b;
	auto generator = [&](int op, int model) {
		b.op(op);
		b.pF32(10); b.pF32(-20); b.pF32(3); b.pF32(90);
		b.pI16(model); b.pI8(11); b.pI8(-1); b.pI8(1);
		b.pI8(40); b.pI8(100); b.pI16(1000); b.pI16(2000);
	};
	generator(0x09E2, 492); b.pShortStr("PARK 123"); b.pGlobal(0);
	generator(0x014B, -1); b.pGlobal(4);
	b.op(0x014C); b.pGlobal(0); b.pI8(101);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(host.count == 2 && host.activated == 1);
	assert(vm.globalInt(0) == 1 && vm.globalInt(4) == 2);
	const auto& g = host.specs[0];
	assert(g.x == 10 && g.y == -20 && g.z == 3 && g.heading == 90);
	assert(g.modelId == 492 && g.prim == 11 && g.sec == -1 && g.forceSpawn);
	assert(g.alarmChance == 40 && g.lockChance == 100 && g.minDelay == 1000 && g.maxDelay == 2000);
	assert(host.specs[1].modelId == -1);
}

static void testPlatesAndTrains() {
	Builder b;
	auto plate = [&](int model, const char* text) {
		b.op(0x0674); b.pI16(model); b.pShortStr(text);
	};
	// Stock scripts use length-prefixed labels with local and array IDs.
	auto label = [&](const char* s) {
		b.u8(scm::PARAM_PASCAL_STR); b.u8(strlen(s));
		for (; *s; ++s) b.u8(*s);
	};
	b.op(0x0006); b.pLocal(0); b.pI16(581);
	b.op(0x0674); b.pLocal(0); label("_IMY_AK");
	b.op(0x0004); b.pGlobal(8); b.pI8(2);
	b.op(0x0004); b.pGlobal(40); b.pI16(461);
	b.op(0x0674); b.pGlobalArr(32,8,6,0,true); label("PREACHER");
	plate(492, "OLD");
	plate(400, "KEEP");
	plate(492, "DS 12345");
	b.op(0x06D7); b.pI8(0);
	b.op(0x0001); b.pI8(0);
	plate(401, "TEMP");
	b.op(0x0771); b.pGlobal(40); b.pI8(2);
	b.op(0x06D7); b.pI8(1);
	b.op(0x0001); b.pI8(0);
	b.op(0x00D8); b.op(0x004E);

	scm::Vm vm;
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0 && vm.rules().randomTrains);
	vm.update(16);
	assert(!vm.rules().randomTrains && vm.globalInt(40) == 461);
	assert(!strcmp(vm.takePlate(492).text,"DS 12345"));
	assert(!*vm.takePlate(492).text && !strcmp(vm.takePlate(400).text,"KEEP"));
	assert(!strcmp(vm.takePlate(581).text,"_IMY_AK"));
	vm.update(16);
	assert(vm.rules().randomTrains);
	auto plate461=vm.takePlate(461);
	assert(!strcmp(plate461.text,"PREACHER") && plate461.design==2);
	vm.update(16);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] Per-model plates, design, replacement and one-shot consumption");
}

static void testCharProofs() {
	using R = scm::EntityRules;
	struct ProofHost : MockHost {
		R actor{R::NoCritical};
		void setCharRules(int id, uint16_t mask, uint16_t bits) override {
			if (id == 100) actor.set(mask, bits);
		}
	} host;
	Builder b;
	for (int mask = 31; mask >= 0; --mask) {
		for (int actor : {1,100}) {
			b.op(0x02AB); b.pI8(actor);
			for (int bit = 1; bit <= 16; bit *= 2) b.pI8(mask & bit ? -1 : 0);
		}
		b.op(1); b.pI8(0);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	for (int mask = 31; mask >= 0; --mask) {
		vm.update(16);
		assert(vm.rules().player.flags == mask && host.actor.flags == (R::NoCritical | mask));
		const int causes[] = {22, 37, scm::Blast, scm::Fall, 0};
		for (int i = 0; i < 5; ++i) {
			const auto kind = R::proofFor(causes[i]);
			assert(kind == (1<<i));
			assert(host.actor.allows(kind,true) == !(mask & kind));
			assert(vm.rules().player.allows(kind) == !(mask & kind));
		}
		assert(host.actor.canDrown() && host.actor.allows(R::proofFor(41)));
	}
	assert(R::proofFor(18)==R::Fire && R::proofFor(38)==R::Bullet);
	assert(R::proofFor(scm::RunOver)==R::Collision && R::proofFor(scm::Rammed)==R::Collision);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] 02AB all 32 proof masks for player and actor, reset and damage categories");
}

static void testTrafficAndProofs() {
	using R = scm::EntityRules;
	struct Host : MockHost {
		R car{R::ProtectTyres};
		void setCarRules(int id, uint16_t mask, uint16_t bits) override {
			assert(id == 1);
			car.set(mask,bits);
		}
	} host;
	Builder b;
	const float scales[] = {0, .1f, .5f, 1, 2, 3, .9f};
	const int limits[] = {0, 1, 3, 5, 10, 15, 5};
	const int causes[] = {22, 37, scm::Blast, scm::Rammed, 0};
	for (int i = 0; i < 7; ++i) {
		b.op(0x01EB); b.pF32(scales[i]);
		b.op(0x02AC); b.pI8(1);
		for (int k = 0; k < 5; ++k) b.pI8(i == k);
		b.op(1); b.pI8(0);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0) >= 0);
	uint16_t phase = 123;
	for (int i = 0; i < 7; ++i) {
		vm.update(16);
		const auto& rules = vm.rules();
		assert(rules.trafficLimit() == limits[i]);
		assert(host.car.flags & R::ProtectTyres);
		for (int k = 0; k < 5; ++k)
			assert(rules.allowsCar(host.car,R::proofFor(causes[k]),true) == (i != k));
		assert(rules.carBurning(host.car,200) == (i != 1));
		assert(!rules.carBurning(host.car,250));
		int n = 0;
		for (int f = 0; f < 240; ++f) n += rules.trafficDue(phase);
		assert(n == int(scales[i]*10));
		if (!i) assert(!phase && !rules.trafficLimit() && rules.pursuitCars(2) > 0);
	}
}

static void testScriptRules() {
	using R = scm::EntityRules;
	struct RulesHost : MockHost {
		R ped{}, car{};
		void setCharRules(int id, uint16_t mask, uint16_t bits) override {
			assert(id == 100);
			ped.set(mask, bits);
		}
		void setCarRules(int id, uint16_t mask, uint16_t bits) override {
			assert(id == 1);
			car.set(mask, bits);
		}
	} host;
	Builder b;
	auto scale = [&](int op, float f) { b.op(op); b.pF32(f); };
	auto toggle = [&](int op, int id, int on) { b.op(op); b.pI8(id); b.pI8(on); };
	auto proofs = [&](int op, int id, int flags) {
		b.op(op); b.pI8(id);
		for (int i = 0; i < 5; ++i) b.pI8((flags >> i) & 1);
	};
	scale(0x01EB, 0.5f); scale(0x03DE, -1); scale(0x03C7, 2);
	toggle(0x04D8, 1, 0); toggle(0x04D8, 100, 0);
	toggle(0x039C, 1, 1); toggle(0x03AB, 1, 1);
	toggle(0x02A9, 100, 1); toggle(0x0446, 100, 0);
	toggle(0x039E, 100, 1); toggle(0x0568, 100, 1);
	proofs(0x02AB, 100, 17); proofs(0x02AB, 1, 10);
	toggle(0x02AA, 1, 1); toggle(0x053F, 1, 0);
	proofs(0x02AC, 1, 31); proofs(0x02AC, 1, 4); toggle(0x03F5, 1, 0);
	b.op(0x0001); b.pI8(0);
	toggle(0x04D8, 1, 1); toggle(0x04D8, 100, 1);
	toggle(0x02A9, 100, 0);
	toggle(0x039C, 1, 0); toggle(0x03AB, 1, 0);
	toggle(0x03F5, 1, 1); toggle(0x0446, 100, 1);
	b.op(0x03F4); b.pI8(0);
	b.op(0x0001); b.pI8(0);
	b.op(0x00D8); b.op(0x004E);

	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	const auto& world = vm.rules();
	auto attempts = [](const scm::WorldRules& rules) {
		uint16_t phase = 0;
		int n = 0;
		for (int i = 0; i < 240; ++i) n += rules.trafficDue(phase);
		return n;
	};
	assert(attempts(world) == 5 && world.trafficLimit() == 3);
	assert(world.carDensity == 0.5f && world.pedDensity == 0 && world.wanted == 2);
	assert(world.player.flags == (R::Fire | R::Collision | R::NoDrown));
	assert(host.ped.flags == (R::Bullet | R::Melee | R::NoDrag | R::NoTarget | R::NoCritical | R::OnlyPlayer | R::NoDrown));
	assert(!world.player.canDrown() && !host.ped.canDrown());
	assert((host.car.flags & R::Watertight) && host.car.collisionScale() == 0.5f);
	assert(!host.ped.allows(R::Fire) && host.ped.allows(R::Fire, true));
	assert(!host.ped.allows(R::Bullet, true));
	assert(!world.allowsCar(host.car, R::Bullet, true));
	vm.update(16);
	assert(!(host.ped.flags & (R::NoCritical | R::NoDrown)));
	assert(host.ped.allows(0) && !host.ped.allows(R::Bullet));
	assert(world.player.canDrown() && host.car.collisionScale() == 1.f);
	scm::Submersion air{};
	for (int i = 0; i < 40; ++i) assert(!air.sample(true));
	assert(air.sample(true) == 3 && air.sample(true) == 3);
	assert(!air.sample(false) && !air.sample(true));
	assert(host.car.flags == (R::Explosion | R::OnlyPlayer | R::ProtectTyres));
	assert(!world.allowsCar(host.car, R::Bullet, true));
	vm.update(16);
	assert(attempts(world) == 10 && world.trafficLimit() == 5);
	assert(world.carDensity == 1 && world.pedDensity == 1 && world.wanted == 1);
	assert(!world.player.flags && world.allowsCar(host.car, R::Bullet, true));
	assert(!world.allowsCar(host.car, R::Explosion, true));
}

static void testTextCommands() {
	struct TextHost : MockHost {
		int clears = 0;
		void clearPrint(const char* key) override {
			assert(!strcmp(key, "SUBTITLE"));
			++clears;
		}
	} host;
	Builder b;
	auto flag = [&](int op, int value) { b.op(op); b.pI8(value); };
	auto display = [&](int op) {
		b.op(op); b.pF32(320); b.pF32(180); b.pShortStr("LOAD_01");
	};
	display(0x033E); // disabled
	flag(0x03F0, 1);
	flag(0x0581, 0); flag(0x0826, 0); flag(0x09BA, 0);
	flag(0x0349, 2); flag(0x03E0, 1); flag(0x0342, 1);
	flag(0x0341, 1); flag(0x0345, 1); flag(0x0348, 0);
	b.op(0x033F); b.pF32(.8f); b.pF32(1.8f);
	b.op(0x0343); b.pF32(610);
	b.op(0x0344); b.pF32(260);
	b.op(0x0340); b.pI16(270); b.pI8(-1); b.pI8(80); b.pI8(90);
	for (int op : {0x060D, 0x081C}) {
		b.op(op); b.pI8(2); b.pI8(3); b.pI8(4); b.pI8(5); b.pI16(255);
	}
	display(0x033E);
	flag(0x03E4, 1);
	display(0x045A); b.pI32(-1234);
	display(0x045B); b.pI8(7); b.pI8(9);
	display(0x07FC); b.pF32(12.25f); b.pI8(2);
	b.op(0x03D5); b.pShortStr("SUBTITLE");
	flag(0x0001, 0);
	b.op(0x033E); b.pF32(20); b.pF32(480); b.pShortStr("OUTSIDE");
	auto scale = [&](float x, float y) { b.op(0x033F); b.pF32(x); b.pF32(y); };
	scale(0, 2); display(0x033E);
	scale(1, -1); display(0x033E);
	scale(3, 6.23f); display(0x033E);
	scale(200, 400);
	for (int i = 0; i < 18; ++i) { display(0x045A); b.pI8(i); }
	flag(0x0001, 0);
	display(0x033E);
	flag(0x03F0, 0);
	flag(0x0581, 1); flag(0x0826, 1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	const auto& text = vm.textCommands();
	assert(!vm.visibility().radar && !vm.visibility().hud && !vm.visibility().zones);
	assert(text.enabled && text.count == 4 && host.clears == 1);
	const auto& first = text.lines[0];
	const auto& s = first.style;
	assert(!strcmp(first.key, "LOAD_01") && first.x == 320 && first.y == 180);
	assert(s.width == .8f && s.height == 1.8f && s.centreSize == 260 && s.wrap == 610);
	assert(s.centre && !s.right && s.justify && !s.proportional && s.background && s.beforeFade);
	assert(s.font == 2 && s.shadow == 2 && s.edge == 2 && s.drop.a == 255 && s.drop.b == 5);
	assert(s.colour.r == 255 && s.colour.g == 0 && s.colour.b == 80 && s.colour.a == 90);
	assert(text.lines[1].style.right && !text.lines[1].style.centre);
	char out[32];
	text.lines[1].format("~r~$~1~", out, sizeof out);
	assert(!strcmp(out, "~r~$-1234"));
	text.lines[2].format("~1~~n~~1~", out, sizeof out);
	assert(!strcmp(out, "7\n9"));
	text.lines[3].format("~1~.~1~", out, sizeof out);
	assert(!strcmp(out, "12.25"));
	vm.update(16);
	assert(text.count == scm::TextCommands::MAX_LINES && text.lines[15].numbers[0] == 14);
	assert(!strcmp(text.lines[0].key,"LOAD_01"));
	assert(text.lines[0].style.width == 3 && text.lines[0].style.height == 6.23f);
	assert(text.lines[1].style.width == 20 && text.lines[1].style.height == 24);
	vm.update(16);
	assert(!text.enabled && !text.count && !vm.stats().activeThreads && !vm.stats().stubbedOpcodes);
	assert(text.style.width == 1 && text.style.height == 1);
	assert(vm.visibility().hud && vm.visibility().radar && !vm.visibility().zones);
	vm.stopAllThreads();
	assert(vm.visibility().zones);
	puts("  [PASS] text styles, number formatting, per-frame capacity and selective clear");
}

static void testVehicleDamagePolicy() {
	using scm::Parent;
	using R=scm::EntityRules;
	struct Host : MockHost {
		R car{};
		void setCarRules(int id,uint16_t mask,uint16_t bits) override {
			assert(id==1);
			car.set(mask,bits);
		}
	} host;
	Builder b;
	auto issue=[&](int op,int value) {
		b.op(op); b.pI8(1); b.pI8(value);
		b.op(1); b.pI8(0);
	};
	issue(0x02AA,1); issue(0x0852,0); issue(0x03F5,0);
	issue(0x03F5,1); issue(0x0852,1); issue(0x02AA,0);
	issue(0x031E,56); issue(0x031E,57); issue(0x031E,56); issue(0x031E,57);
	issue(0x031E,57); issue(0x051C,100); issue(0x051D,2); issue(0x051C,1);
	issue(0x051C,100); issue(0x051D,2); issue(0x031E,49);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	auto step=[&]() { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.thread(tid)->condResult; };
	const auto& rules=vm.rules();
	step();
	assert(!rules.allowsCar(host.car,R::Melee) && rules.allowsCar(host.car,R::Melee,true));
	assert(!rules.carBurning(host.car,200) && rules.carBurning(host.car,200,true));
	step();
	assert((host.car.flags&R::HideDamage) && rules.allowsCar(host.car,R::Melee,true));
	step();
	assert(!rules.allowsCar(host.car,R::Melee,true) && !rules.carBurning(host.car,200,true));
	step();
	assert(host.car.flags==(R::OnlyPlayer|R::HideDamage));
	step();
	assert(host.car.flags==R::OnlyPlayer);
	step();
	assert(host.car.flags==0);
	auto& d=vm.damage;
	d.setCause(Parent::Car,1,0);
	assert(step() && step());
	d.setCause(Parent::Car,1,22);
	assert(!step() && step());
	d.setCause(Parent::Car,1,scm::Rammed);
	d.vehicleImpact(1,2,100);
	assert(!step() && step() && step() && !step());
	vm.entityRemoved(Parent::Char,100);
	assert(!step() && step() && step());
	d.vehicleImpact(1,0,1);
	assert(d.matches(Parent::Car,1,Parent::Char,1));
	d.record(Parent::Car,1,Parent::None,0);
	assert(!d.matches(Parent::Car,1,Parent::Char,1));
	d.vehicleImpact(1,2,101);
	vm.entityRemoved(Parent::Car,1);
	assert(!d.matches(Parent::Car,1,Parent::Char,101));
	assert(!d.matchesCause(Parent::Car,1,scm::AnyWeapon));
	puts("  [PASS] vehicle damage flags, weapon classes, driver attribution and reuse");
}

static void testDamageCauses() {
	using scm::Parent;
	Builder b;
	auto query = [&](int op, int type, bool neg = false) {
		b.op(op, neg); b.pI8(1); b.pI8(type);
		b.op(1); b.pI8(0);
	};
	auto clear = [&](int op) { b.op(op); b.pI8(1); };
	query(0x031D, 0);
	query(0x031D, 0);
	query(0x031E, 22);
	query(0x031E, 0, true);
	clear(0x054E); query(0x031D, 0);
	clear(0x0468); query(0x031E, 22);
	query(0x051C, 100);
	clear(0x0467); query(0x031D, 0);
	clear(0x054F); query(0x031E, scm::Blast);
	query(0x031E, 22);
	query(0x031E, -1);
	b.op(0x004E);
	scm::Vm vm;
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	auto& d = vm.damage;
	assert(!tick());
	d.record(Parent::Car, 1, Parent::Char, 100);
	d.record(Parent::Char, 1, Parent::Car, 1);
	d.setCause(Parent::Char, 1, 0);
	d.setCause(Parent::Car, 1, 22);
	assert(tick() && tick() && tick());
	assert(tick() && !d.matches(Parent::Char, 1, Parent::Car, 1));
	assert(!tick() && tick() && !tick());
	d.setCause(Parent::Car, 1, 22);
	d.setCause(Parent::Car, 1, scm::Blast);
	assert(tick() && !tick() && !tick());
	d.record(Parent::Car, 1, Parent::Char, 100);
	vm.entityRemoved(Parent::Char, 100);
	assert(d.matchesCause(Parent::Car, 1, scm::Blast));
	vm.entityRemoved(Parent::Car, 1);
	assert(!d.matchesCause(Parent::Car, 1, scm::Blast));
	d.setCause(Parent::Char, 115, scm::RunOver);
	assert(d.matchesCause(Parent::Char, 115, scm::RunOver));
	vm.stopAllThreads();
	assert(!d.matchesCause(Parent::Char, 115, scm::RunOver));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] damage type zero, exact match, replacement, independent clears and slot reuse");
}

static void testNpcStatsAndPause() {
	struct Host : MockHost {
		scm::ActorState state{};
		bool doesCharExist(int actor) override { return actor==100; }
		bool isCharDead(int actor) override { return !doesCharExist(actor); }
		void taskStand(int,int) override { assert(false && "Pause must not replace the body clip"); }
		void setMaxHealth(int actor,int hp) override {
			assert(actor==100);
			state.maxHealth=hp;
		}
	} host;
	Builder b;
	auto density=[&](float value) { b.op(0x03DE); b.pF32(value); };
	auto pause=[&](int ms) { b.op(0x05B9); b.pI8(100); b.pI8(ms); };
	auto status=[&](int offset) {
		b.op(0x062E); b.pI8(100); b.pI16(0x05B9); b.pGlobal(offset);
		b.op(1); b.pI8(0);
	};
	density(.5f);
	b.op(0x08AF); b.pI8(100); b.pI16(250);
	pause(40); status(0);
	status(4);
	density(0); status(8);
	density(2); pause(0); status(12);
	pause(-1); status(16);
	b.op(0x0687); b.pI8(100); status(20);
	b.op(0x00D8); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	const auto& r=vm.rules();
	assert(vm.globalInt(0)==1 && r.pedLimit(32,12)==6 && r.pedLimit(2,2)==1);
	assert(host.state.cappedHealth(300)==250 && host.state.cappedHealth(50)==50);
	assert(scm::ActorState::healthRatio(125,&host.state)==.5f);
	assert(scm::ActorState::healthRatio(50,nullptr)==.5f);
	vm.update(39); assert(vm.globalInt(4)==1);
	vm.update(1); assert(vm.globalInt(8)==7 && !r.pedLimit(32,12) && !r.pedLimit(2,2));
	vm.update(16); assert(vm.globalInt(12)==7 && r.pedLimit(5,12)==10 && r.pedLimit(32,12)==12);
	vm.update(16); assert(vm.globalInt(16)==1);
	vm.update(16); assert(vm.globalInt(20)==7);
	vm.update(16); assert(r.pedDensity==1);
}

static void testDamageEntities() {
	using scm::Parent;
	struct ContactHost : MockHost {
		int car=0,slot=-1;
		int contactSlot(Parent kind,int h) override {
			return kind==Parent::Car && h==1 ? contacts::car(slot) : -1;
		}
		bool isPlayerInCar(int h) override { return h==car; }
		int passengerCar(int h) override { return h==101 ? car : 0; }
		int occupiedVehicleSlot(int h) override { return h==1 ? slot : -1; }
		bool charTouchingCar(int actor, int car) override { return actor == 100 && car == 2; }
	} host;
	Builder b;
	auto query = [&](int op, int victim, int other) {
		b.op(op); b.pI8(victim); b.pI8(other);
		b.op(1); b.pI8(0);
	};
	query(0x051D, 2, 1);
	query(0x051D, 2, 1);
	query(0x051D, 2, 1);
	query(0x0547, 100, 2);
	query(0x051B, 100, 2);
	query(0x051D, 2, 1);
	query(0x051C, 2, 1);
	query(0x051C, 2, 1);
	query(0x051D, 2, 1);
	query(0x051A, 100, 1);
	query(0x051A, 100, 1);
	query(0x051A, 100, 101);
	query(0x051A, 100, 1);
	query(0x051A, 100, 1);
	query(0x051A, 100, 1);
	query(0x051B, 100, 2);
	b.op(0x054E); b.pI8(100);
	query(0x051B, 100, 2);
	query(0x051C, 2, 1);
	b.op(0x054F); b.pI8(2);
	query(0x051C, 2, 1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	auto& d = vm.damage;
	d.vehicleImpact(2,0,1,4);
	assert(!tick());
	host.slot=4;
	assert(tick());
	d.forgetAmbient(4);
	assert(!tick());
	host.slot=-1;
	assert(tick() && !tick());
	d.record(Parent::Car, 2, Parent::Car, 1);
	assert(tick() && !tick());
	d.record(Parent::Car, 2, Parent::Char, 1);
	assert(tick() && !tick());
	d.record(Parent::Char, 100, Parent::Char, 1);
	assert(tick());
	d.record(Parent::Char, 100, Parent::Car, 2);
	host.car=2;
	assert(tick() && tick());
	host.car=3;
	assert(!tick());
	d.recordAmbient(100,0);
	host.slot=0;
	assert(tick());
	d.forgetAmbient(0);
	assert(!tick());
	d.record(Parent::Char, 100, Parent::Car, 2);
	assert(tick() && !tick() && tick() && !tick());
	d.record(Parent::Char, 1, Parent::Car, 2);
	d.record(Parent::Car, 2, Parent::Char, 100);
	d.record(Parent::Car, 1, Parent::Char, 100);
	vm.entityRemoved(Parent::Car, 2);
	assert(!d.matches(Parent::Char, 1, Parent::Car, 2));
	assert(!d.matches(Parent::Car, 2, Parent::Char, 100));
	assert(d.matches(Parent::Car, 1, Parent::Char, 100));
	vm.entityRemoved(Parent::Char, 100);
	assert(!d.matches(Parent::Car, 1, Parent::Char, 100));
	assert(!d.matches(Parent::Car, 0, Parent::Char, 0));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] damage source kinds, touch without damage, explicit clear and slot reuse");
}

static void testStuckCars() {
	struct CheckHost : MockHost {
		float pos = 0;
		bool inverted = true, wet = false, available = false;
		int tries = 0;
		bool isCarDead(int car) override { return car != 3; }
		bool isCarUpsideDown(int car) override { return car == 3 && inverted; }
		bool carInWater(int car) override { return car == 3 && wet; }
		bool getCarPos(int car, float& x, float& y, float& z) override {
			x = pos; y = z = 0;
			return car == 3;
		}
		bool recoverCar(int car, int nodes) override {
			assert(car == 3 && nodes == 4);
			++tries;
			if (!available) return false;
			pos = 100;
			wet = inverted = false;
			return true;
		}
	} host;
	Builder b;
	auto car = [&](int op) { b.op(op); b.pI8(3); };
	auto query = [&](int op) { car(op); b.op(1); b.pI8(0); };
	auto add = [&] { car(0x03CC); b.pF32(1); b.pI16(1000); };
	car(0x0190); add(); query(0x06FC);
	query(0x03CE); query(0x03CE); query(0x03CE);
	query(0x018F); query(0x018F);
	car(0x03CD); query(0x06FC); query(0x018F);
	car(0x0191); query(0x018F);
	car(0x072F); b.pF32(1); b.pI16(500);
	b.pI8(0); b.pI8(0); b.pI8(1); b.pI8(4); query(0x06FC);
	query(0x03CE); query(0x02BF); query(0x02BF); query(0x03CE);
	query(0x06FC);
	add(); query(0x06FC);
	b.op(0x00D8); query(0x06FC);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&](int ms) {
		vm.update(ms);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(tick(1));
	host.pos = .6f;
	assert(!tick(500));
	host.pos = 1.2f;
	assert(!tick(500) && tick(1000));
	assert(!tick(0) && tick(1));
	assert(!tick(1) && tick(1) && !tick(1));
	assert(tick(1) && tick(500) && !host.tries);
	host.wet = true;
	assert(tick(1) && host.tries == 1);
	host.available = true;
	assert(tick(999) && host.tries == 1);
	assert(!tick(1) && host.tries == 2 && host.pos == 100);
	vm.entityRemoved(scm::Parent::Car, 3);
	assert(!tick(1) && tick(1) && !tick(1));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	scm::CarCheck check{};
	check.watch(host, 3, 1, 1000, scm::CarCheck::Stuck, 4);
	check.tick(host, 3, 1000);
	assert(host.tries == 3 && !check.stuck());
	check.watch(host, 3, 1, 5000, scm::CarCheck::Flipped, 4);
	host.inverted = true;
	check.tick(host, 3, 1999);
	host.inverted = false;
	check.tick(host, 3, 1);
	host.inverted = true;
	check.tick(host, 3, 1000);
	check.roofEnabled = true;
	check.tick(host, 3, 1000);
	assert(host.tries == 3 && check.roofMs == 1000);
	check.roofEnabled = false;
	check.tick(host, 3, 1);
	assert(host.tries == 4 && !host.inverted);
	puts("  [PASS] stuck displacement, roof timing, water recovery, retry and handle cleanup");
}

static void testCarEscorts() {
	using scm::Escort;
	struct EscortHost : MockHost {
		int calls = 0;
		void carEscort(int car, int target, Escort side) override {
			assert(car == 3 && target == 7 && int(side) == calls);
			++calls;
		}
	} host;
	Builder b;
	for (int op = 0x05F1; op <= 0x05F4; ++op) {
		b.op(op); b.pI8(3); b.pI8(7);
		b.op(op); b.pI8(3); b.pI8(3);
	}
	b.op(1); b.pI8(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	vm.update(16);
	assert(tid >= 0 && !vm.thread(tid)->faulted && host.calls == 4);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);

	const float lead[] = {25, 10}, east[] = {1, 0}, north[] = {0, 1}, west[] = {-1, 0};
	const float follower[] = {25, 0};
	const auto l = scm::escortGoal(Escort::Left, follower, lead, east, north, 0);
	const auto r = scm::escortGoal(Escort::Right, follower, lead, east, north, 0);
	const auto f = scm::escortGoal(Escort::Front, follower, lead, east, north, 0);
	const auto bck = scm::escortGoal(Escort::Rear, follower, lead, east, north, 0);
	assert(l.x == 21 && r.x == 29 && l.y == 10 && r.y == 10);
	assert(f.x == 25 && f.y == 20 && bck.x == 25 && bck.y == 0 && !bck.speed);
	const auto moving = scm::escortGoal(Escort::Rear, follower, lead, east, north, .1f);
	assert(moving.x == 25 && moving.y > 0 && moving.speed == 5);
	const float ahead[] = {25, 4}, behind[] = {25, -10};
	assert(!scm::escortGoal(Escort::Rear, ahead, lead, east, north, .1f).speed);
	assert(scm::escortGoal(Escort::Rear, behind, lead, east, north, .1f).speed == 10);
	const auto turn = scm::escortGoal(Escort::Right, follower, lead, north, west, .1f);
	assert(turn.x < 25 && turn.y == 14);
	puts("  [PASS] four escort commands, self-target rejection, rotated slots and speed matching");
}

static void testRoadCommands() {
	struct RoadHost : MockHost {
		float heading = 0, speed = 0, traction = 0;
		int turns = 0, wandering = 0;
		scm::RouteRandom route{};
		bool getCarPos(int car, float& x, float& y, float& z) override {
			x = 10; y = 20; z = 0;
			return car == 3;
		}
		void setCarHeading(int car, float angle) override { assert(car == 3); heading = angle; ++turns; }
		void setCarForwardSpeed(int car, float value) override { assert(car == 3); speed = value; }
		void setCarTraction(int car, float value) override { assert(car == 3); traction = value; }
		void setCarRouteSeed(int car, int seed) override { assert(car == 3); route.seed(seed); }
		void carWander(int car) override { wandering = car; }
	} host;
	Builder b;
	auto cmd = [&](int op) { b.op(op); b.pI8(3); };
	auto brake = [&](int on) { b.op(0x0221); b.pI8(0); b.pI8(on); b.op(1); b.pI8(0); };
	cmd(0x039F); b.pF32(5); b.pF32(20);
	cmd(0x039F); b.pF32(10); b.pF32(20);
	cmd(0x04BA); b.pF32(-6.5f);
	cmd(0x0423); b.pF32(.75f);
	cmd(0x048B); b.pI8(0);
	cmd(0x00A8);
	brake(1);
	cmd(0x039F); b.pF32(15); b.pF32(20);
	brake(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	vm.update(16);
	assert(!vm.thread(tid)->faulted && vm.rules().controls.brakeCar);
	assert(host.turns == 1 && fabsf(host.heading - 90) < .01f);
	assert(host.speed == -6.5f && host.traction == .75f && host.wandering == 3);
	assert(host.route.seeded && host.route.state == 0);
	scm::RouteRandom other{};
	other.seed(0);
	const auto first = host.route.next();
	assert(first == other.next() && first != host.route.next());
	host.route.seed(0);
	assert(host.route.next() == first);
	vm.update(16);
	assert(!vm.thread(tid)->faulted && !vm.rules().controls.brakeCar);
	assert(host.turns == 2 && fabsf(host.heading + 90) < .01f);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] road headings, signed speed, AI traction, route seeds, wander and player brakes");
}

static void testCarAccess() {
	for (uint8_t mode = 0; mode < 8; ++mode) {
		const scm::CarAccess access{mode};
		assert(access.canEnter(true) == (mode <= 1 || mode == 6));
		assert(access.canEnter(false) == (mode <= 1 || mode == 3 || mode == 6));
		assert(access.canDamageDoors() == (mode <= 1 || mode == 7));
		assert(access.canPlayerExit() == (mode != 4));
	}
	struct AccessHost : MockHost {
		scm::CarAccess access{};
		scm::CarLights lights{};
		void setCarLock(int car, int mode) override { assert(car == 3); access.lock = mode; }
		int carLock(int car) override { return car == 3 ? access.lock : 0; }
		void setCarLights(int car, bool on) override {
			assert(car == 3);
			lights.manual = on ? scm::CarLights::On : scm::CarLights::Off;
		}
		void forceCarLights(int car, int mode) override { assert(car == 3); lights.forced = mode; }
	} host;
	Builder b;
	auto set = [&](int op, int value) { b.op(op); b.pI8(3); b.pI8(value); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	set(0x020A, 3); set(0x020A, -1);
	b.op(0x09B3); b.pI8(3); b.pLocal(1);
	set(0x0919, 1); wait();
	set(0x020A, 4); set(0x067F, 1); set(0x067F, 3); wait();
	set(0x020A, 1); set(0x067F, 0); wait();
	set(0x0919, 0); set(0x067F, 2);
	b.op(0x0A37); b.pI8(1); wait();
	b.op(0x0A37); b.pI8(0); wait();
	set(0x067F, 0); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return host.lights.enabled(false, false, vm.rules().vehicleBlackout);
	};
	assert(host.lights.enabled(true, true, false) && !host.lights.enabled(true, false, false));
	assert(tick() && vm.thread(tid)->locals[1].i == 3);
	assert(!host.access.canEnter(true) && host.access.canEnter(false));
	assert(!tick() && !host.access.canPlayerExit() && !host.access.canEnter(false));
	assert(tick() && host.access.canPlayerExit() && host.access.canEnter(true));
	assert(!tick() && vm.rules().vehicleBlackout);
	assert(tick() && !vm.rules().vehicleBlackout);
	assert(!tick() && !host.lights.enabled(true, true, false));
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] vehicle lock modes, light overrides, blackout and restoration");
}

static void testCarParts() {
	using Action = scm::PartAction;
	struct DamageHost : MockHost {
		scm::DoorInfo door;
		bool panel = false, burst = false;
		float boot = 0;
		int state=-1;
		void controlDoor(int car,int d,int status,float ratio) override {
			state=status;
			setDoorRatio(car,d,ratio);
		}
		void setDoorRatio(int car, int d, float value) override {
			assert(car == 3);
			if (d == 1) boot = value;
			if (d == 2) door.ratio = value;
		}
		scm::DoorInfo carDoorInfo(int car, int d) override {
			assert(car == 3 && d == 2);
			return door;
		}
		void changeCarPart(int car, bool body, int part, Action action, bool debris) override {
			assert(car == 3 && part == (body ? 5 : 2));
			assert(debris == (body && action == Action::Remove));
			if (body) panel = action != Action::Repair;
			else door = {0, action != Action::Repair, action == Action::Remove};
		}
		bool carVisiblyDamaged(int car) override { return car == 3 && (panel || door.damaged); }
		void setTyreBurst(int car, int wheel, bool value) override {
			assert(car == 3 && wheel == 1);
			burst = value;
		}
		bool tyreBurst(int car, int wheel) override { return car == 3 && wheel == 1 && burst; }
	} host;
	Builder b;
	auto car = [&](int op) { b.op(op); b.pI8(3); };
	auto part = [&](int op, int id) { car(op); b.pI8(id); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	car(0x04E1); part(0x08A6, 2); b.pF32(.5f);
	part(0x095F, 2); b.pLocal(1); part(0x08A7, 2); wait();
	part(0x095E, 2); b.pI8(3); b.pF32(1.f);
	part(0x095E, 2); b.pI8(5); b.pF32(0.f); part(0x08A7, 2); wait();
	car(0x0508); part(0x08A7, 2); wait();
	part(0x04FE, 1); part(0x0496, 1); wait();
	part(0x0730, 5); car(0x03C9); wait();
	part(0x073C, 2); part(0x09BB, 2); wait();
	part(0x0689, 2); b.pI8(0); part(0x08A7, 2); wait();
	part(0x0697, 5); b.pI8(1); part(0x068A, 2); car(0x03C9); wait();
	part(0x0698, 5); car(0x03C9); wait();
	part(0x0699, 1); part(0x0496, 1); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(!tick() && host.boot == 1 && vm.thread(tid)->locals[1].f == .5f);
	assert(tick() && host.state==3 && !tick() && host.boot == 0);
	assert(tick() && tick() && tick());
	assert(tick() && host.door.missing);
	assert(tick() && !host.door.damaged && host.panel);
	assert(!tick() && host.burst && !tick());
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] car door ratios, missing doors, panels and individual tyre repairs");
}

static void testGarages() {
	struct GarageHost : MockHost {
		scm::Garages bays;
		scm::Garages* garages() override { return &bays; }
		bool doesCarExist(int id) override { return id == 3; }
		bool paint = true, sprayed = true, repaired = false;
		void fixCar(int id) override { assert(id == 3); repaired = true; }
		void setCanRespray(int id, bool on) override { assert(id == 3); paint = on; }
		bool takeRespray(int id) override {
			assert(id == 3);
			const bool result = sprayed;
			sprayed = false;
			return result;
		}
		int carColourCount(int id) override { return id == 3 ? 5 : 0; }
	} host;
	auto& bays = host.bays;
	char data[] = "inst\nend\ngrge\r\n0, 0, 0, 4, 4, -4, 4, 5, 1, 5, bay\r\n"
	              "10, 0, 0, 10, 5, 15, 0, 5, 1, 5, BAY\ninvalid\nend\n";
	bays.parse(data);
	assert(bays.count == 2);
	const float inside[] = {0, 4, 1}, outside[] = {3, 1, 1}, other[] = {11, 1, 1};
	auto& g=bays.entries[0];
	assert(bays.doorAt(0,32,8)==&g && !bays.doorAt(0,32,200));
	assert(!g.advance(true,false,24) && g.lift==24);
	assert(g.advance(false,true,24) && g.lift==48);
	assert(!g.advance(false,false,36) && g.lift==12);
	assert(!g.advance(false,false,24) && !g.lift);
	assert(!g.advance(false,true,24) && !g.lift);
	bays.stored[0].model=492;
	bays.repairing=1;
	bays.removed(1);
	assert(bays.repairing==-1 && bays.stored[0].model==492);
	bays.reset();
	assert(bays.quote(0, 3, outside, 100) < 0 && bays.quote(0, 3, inside, 99) == scm::Garages::Poor);
	assert(bays.quote(0, 3, inside, 100, false) == scm::Garages::Rejected);
	assert(bays.quote(0, 3, inside, 100, true, false) == scm::Garages::Clean);
	assert(bays.quote(0, 3, inside, 100, true, true, false) == scm::Garages::Stop);
	assert(bays.serviced == -1);
	assert(!bays.stored[0].model && bays.quote(0, 3, inside, 100) == 100);
	bays.serviced=0;
	assert(bays.quote(0, 3, inside, 500) < 0);
	assert(bays.quote(0, 3, outside, 100) < 0 && bays.quote(0, 3, other, 100) == 100);
	bays.reset();
	Builder b;
	auto named = [&](int op) { b.op(op); b.pShortStr("Bay"); };
	auto wait = [&] { b.op(1); b.pI8(0); };
	named(0x02B9); named(0x03B1); wait();
	named(0x0299); named(0x03B0); wait();
	named(0x0361); named(0x03B0); wait();
	named(0x0360); named(0x03B0); wait();
	named(0x02FA); b.pI8(19); named(0x03B1); wait();
	named(0x02FA); b.pI8(5); named(0x093A); b.pI8(1);
	named(0x021B); b.pI8(3); b.op(0x0294); b.pI8(3); b.pI8(0);
	b.op(0x0A30); b.pI8(3);
	b.op(0x097D); b.pI8(3); b.pLocal(1);
	b.op(0x0A15); b.pI8(3); wait();
	b.op(0x0A15); b.pI8(3); wait();
	b.op(0x0A14); b.pI8(1); named(0x03B1); wait();
	b.op(0x0A14); b.pI8(0); named(0x093A); b.pI8(0);
	b.op(0x0335); b.pI8(1); b.op(0x03B1); b.pShortStr("MISSING"); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(tick() && bays.entries[1].inactive && bays.quote(0, 3, other, 100) < 0);
	assert(!tick() && !g.inactive); // opening command alone does not move the door
	assert(g.advance(true,false,48));
	assert(tick() && g.door==scm::Garage::Closed);
	assert(!g.advance(false,false,12));
	assert(!tick() && g.door==scm::Garage::Open);
	bays.entries[1].advance(true,false,12);
	assert(!tick()); // mid travel, neither fully open nor fully closed
	g.advance(false,false,48);
	assert(bays.entries[1].type == 19 && bays.quote(0, 3, inside, 100) < 0);
	assert(tick() && !host.paint && host.repaired && vm.thread(tid)->locals[1].i == 5);
	assert(bays.quote(1, 2, other, 100) < 0 && bays.quote(1, 3, other, 0) == 0);
	vm.entityRemoved(scm::Parent::Car, 3);
	assert(!bays.entries[0].target && !tick() && tick() && bays.quote(2, 0, inside, 100) < 0);
	assert(!tick() && bays.quote(2, 0, inside, 0) == 0);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] garage labels, rotated bays, pricing, access flags and respray events");
}

static void testRestarts() {
	struct RestartHost : MockHost {
		int hp = 100;
		void setPlayerHealth(int value) override { hp = value; }
		void resetUponResurrection() override { hp = 100; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto pos = [&](int op, float x) { b.op(op); b.pF32(x); b.pF32(0); b.pF32(10); };
	auto add = [&](int op, float x, int level) { pos(op, x); b.pF32(90); b.pI8(level); };
	add(0x016C, 100, 0); add(0x016C, 100, 0);
	add(0x016C, 10, 1); add(0x016D, 70, 0);
	pos(0x08DF, 30); b.pF32(5); b.pF32(180);
	pos(0x08E0, 40); b.pF32(2); b.pF32(0);
	b.op(0x08DD); b.pI8(0); b.op(0x08DE); b.pI8(1);
	wait();
	pos(0x09FF, 50); pos(0x016E, 60); b.pF32(270); wait();
	pos(0x016E, 90); b.pF32(0); b.op(0x01F6); wait();
	b.op(0x00D8); b.op(0x0970); wait();
	b.op(0x0974); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	auto& r = vm.restarts();
	scm::RestartPoint result{};
	auto pick = [&](bool police, float x, int cities) {
		assert(r.choose(police, x, 0, .5f, cities, result));
		return result.x;
	};
	tick();
	assert(r.hospital.count == 2 && r.police.count == 1 && !r.deathPenalties && r.arrestPenalties);
	assert(pick(false, 9, 0) == 100 && pick(false, 9, 1) == 10 && fabsf(result.heading - 1.570796f) < .001f);
	assert(pick(false, 25, 0) == 30 && fabsf(result.heading - 3.141593f) < .001f);
	assert(pick(false, 24, 0) == 100 && pick(true, 30, 0) == 70 && pick(true, 42, 0) == 40);
	tick();
	assert(pick(true, 40, 0) == 60 && fabsf(result.heading - 4.712389f) < .001f);
	assert(pick(false, 30, 0) == 50 && result.heading == .5f);
	tick(); assert(pick(true, 10, 1) == 50);
	tick(); assert(host.hp == 0 && pick(true, 10, 1) == 70);
	tick(); assert(host.hp == 100);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	vm.stopAllThreads();
	assert(r.hospital.count == 2);
	assert(vm.resetForLoad(false) && !r.choose(false, 0, 0, 0, 3, result) && r.deathPenalties);
	for (int i = 0; i <= scm::Restarts::Capacity; ++i) r.hospital.add({(float)i, 0, 0, 0}, 0);
	assert(r.hospital.count == scm::Restarts::Capacity && r.police.count == 0);
	puts("  [PASS] restart priorities, city unlocks, headings, penalties, cleanup and reload");
}

static void testPoliceRules() {
	struct PoliceHost : MockHost {
		int stars = 5;
		peddata::Zone zone{};
		int wantedLevel() override { return stars; }
		void setWanted(int level, bool noDrop) override {
			if (!noDrop || level > stars) stars = level;
		}
		peddata::Zone* scriptZone(const char* name) override {
			return !strcmp(name, "GAN1") ? &zone : nullptr;
		}
		bool arrested(int actor) override { return actor == 1; }
		scm::VehicleInfo occupiedVehicle(int actor) override {
			return {scm::VehicleInfo::Other, actor == 100 ? 596 : 416};
		}
		bool policeVehicleInBox(const float* lo, const float* hi) override {
			return lo[0] == -2 && lo[1] == 1 && lo[2] == 8 && hi[0] == 5 && hi[1] == 4 && hi[2] == 9;
		}
	} host;
	Builder b;
	auto one = [&](int op, int arg) { b.op(op); b.pI8(arg); };
	auto player = [&](int op, int n) { one(op, 0); b.pI8(n); };
	auto zone = [&](const char* key, int n) { b.op(0x09B7); b.pShortStr(key); b.pI8(n); };
	auto wait = [&] { one(1, 0); };
	one(0x01F0, 2); b.op(0x050F); b.pLocal(0);
	one(0x01C0, 0); b.pLocal(1);
	zone("GAN1", 1); zone("MISSING", 0);
	player(0x01F7, 1); one(0x099E, 0);
	player(0x010F, 2); wait();
	player(0x03BF, 1); player(0x01F7, 0);
	player(0x010F, 1); wait();
	player(0x03BF, 0); zone("GAN1", 0);
	one(0x056C, 100); wait();
	one(0x056C, 1); wait();
	b.op(0x09C3);
	for (int n : {5, 1, 9, -2, 4, 8}) b.pF32((float)n);
	wait();
	one(0x0741, 1); wait();
	one(0x0741, 100); wait();
	player(0x01F7, 1); player(0x03BF, 1); b.op(0x00D8); wait();
	one(0x01F0, -1); wait();
	one(0x01F0, 99); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	const auto& rules = vm.rules();
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(!tick() && host.stars == 2 && host.zone.noCops);
	assert(vm.thread(tid)->locals[0].i == 2 && vm.thread(tid)->locals[1].i == 2);
	assert(!rules.randomCops && !rules.pursuit(2) && !rules.ignoresPlayer(false));
	assert(tick() && rules.ignoresPlayer(false) && rules.ignoresPlayer(true) && host.stars == 2);
	assert(tick() && !host.zone.noCops && rules.pursuit(2) && !rules.pursuit(0));
	assert(!tick() && tick() && tick() && !tick());
	tick(); assert(rules.randomCops && !rules.policeIgnore && !rules.everyoneIgnore && rules.maxWanted == 2);
	tick(); assert(host.stars == 0 && rules.maxWanted == 0);
	tick(); assert(rules.maxWanted == 6);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] wanted cap, police response, patrols, zone overrides and vehicle queries");
}

static void testCollisionLoading() {
	// Two remote owners can share a scan, but a different target must not
	// inherit its completion. An older ticket must not wait for a newer job.
	ds::WorldHeader h{};
	h.gridW = h.gridH = 10;
	h.sectorSize = 50;
	world::EntityCollisionSearch remote{};
	scm::CollisionLoad first{}, second{}, neighbour{};
	first.begin(true,true);
	second.begin(true,true);
	neighbour.begin(true,true);
	assert(remote.poll(h,25,50,10,first.ticket) && first.ticket);
	assert(remote.poll(h,25.5f,50,10,neighbour.ticket) && first.ticket==neighbour.ticket);
	assert(remote.poll(h,25,50,24,second.ticket) && !second.ticket);
	assert(remote.poll(h,300,400,10,second.ticket) && !second.ticket);
	remote.search.ticks = 0;
	assert(remote.poll(h,300,400,10,second.ticket) && second.ticket != first.ticket);
	first.tick(remote.poll(h,25,50,10,first.ticket));
	assert(!first.frames && !first.ticket);
	neighbour.begin(false,false);
	assert(!neighbour.ticket && !neighbour.frames && neighbour.mode==scm::CollisionLoad::Skip);
	assert(remote.poll(h,300,400,10,second.ticket));
	for (int i=0;i<240;++i) second.tick(true);
	assert(!second.frames && !second.ticket);
	remote.search = {};
	assert(!remote.poll(h,NAN,0,10,first.ticket));
	assert(!remote.poll(h,500,0,10,first.ticket));
	remote.serial = UINT16_MAX;
	assert(remote.poll(h,20,20,10,first.ticket) && first.ticket==1);
	remote.search.count = 2;
	remote.search.candidates[0] = {7,0};
	remote.search.candidates[1] = {12,1};
	assert(!remote.verify([](uint16_t id) { return id==7; }));
	assert(remote.search.collisionCursor==1);
	assert(remote.verify([](uint16_t) { return true; }));
	remote.serviceOwners();
	remote.serviceOwners();
	assert(remote.poll(h,20,20,10,first.ticket));
	for (int i=0;i<3;++i) remote.serviceOwners();
	assert(!remote.poll(h,20,20,10,first.ticket));
	struct CollisionHost : MockHost {
		scm::CollisionLoad car{}, ped{};
		bool carFrozen = false, pedFrozen = false;
		void freezeCar(int id, bool state) override { assert(id == 3); carFrozen = state; }
		void freezeChar(int id, bool state) override { assert(id == 100); pedFrozen = state; }
		void loadCarCollision(int id, bool load) override { assert(id == 3); car.begin(load, true); }
		void loadCharCollision(int id, bool load) override {
			assert(id == 1 || id == 100);
			if (id == 100) ped.begin(load, true);
		}
		bool carWaitingCollision(int id) override { return id == 3 && car.frames; }
		bool charWaitingCollision(int id) override { return id == 100 && ped.frames; }
	} host;
	Builder b;
	auto toggle = [&](int op, int id, bool state) { b.op(op); b.pI8(id); b.pI8(state); };
	auto test = [&](int op, int id) { b.op(op); b.pI8(id); b.op(1); b.pI8(0); };
	// 0519 changes only the manual lock, including during a pending 0587.
	toggle(0x0519, 3, true); test(0x04F1, 3);
	toggle(0x0587, 3, true); toggle(0x0519, 3, false); test(0x04F1, 3);
	toggle(0x0519, 3, true); test(0x04F1, 3);
	toggle(0x0574, 3, true); toggle(0x0575, 100, true); toggle(0x0575, 1, true);
	test(0x04F1, 3); test(0x04F0, 100);
	toggle(0x0587, 3, true); toggle(0x0588, 100, true);
	test(0x04F1, 3); test(0x04F0, 100);
	test(0x84F0, 100); test(0x04F1, 3);
	toggle(0x0574, 3, false); toggle(0x0575, 100, false);
	test(0x04F1, 3); test(0x04F0, 100);
	toggle(0x0587, 3, false); toggle(0x0588, 100, false);
	test(0x04F1, 3); test(0x04F0, 100);
	b.op(0x00D8); test(0x04F1, -1); test(0x04F0, -1);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	assert(!tick() && host.carFrozen && host.car.mode == scm::CollisionLoad::Normal);
	assert(tick() && !host.carFrozen && host.car.mode == scm::CollisionLoad::Request);
	host.car.tick(true);
	assert(tick() && host.carFrozen && host.car.frames == 239);
	assert(!tick() && !tick() && host.carFrozen && host.pedFrozen);
	assert(vm.rules().skipPlayerCollisionLoad && vm.rules().playerFrozen);
	assert(tick() && tick());
	host.ped.tick(false);
	for (int i = 0; i < 240; ++i) host.car.tick(true);
	assert(tick() && !tick() && host.carFrozen && host.pedFrozen);
	assert(tick() && tick() && !host.carFrozen && !host.pedFrozen);
	assert(!tick() && !tick() && !tick() && !tick());
	assert(!vm.rules().playerFrozen && !vm.rules().skipPlayerCollisionLoad);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] SCM collision requests, timeout, independent freeze and cleanup");
}

static void testMinigameAndVehicles() {
	struct GameHost : MockHost {
		int passengerCar(int actor) override { return actor == 100 ? 2 : 0; }
		int speechModel(int actor) override { return actor == 100 ? 7 : -1; }
		int getPlayerCarHandle() override { return 1; }
		scm::VehicleInfo carInfo(int car) override {
			if (car == 1) return {scm::VehicleInfo::Other, 438};
			if (car == 2) return {scm::VehicleInfo::Heli, 487, 10, 80, -.6f, .8f, 1.f, true};
			return {};
		}
		void readSticks(int pad, int32_t& x, int32_t& y, int32_t& rx, int32_t& ry) override {
			if (!pad) { x = -128; y = 128; rx = 21; ry = -42; }
		}
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto one = [&](int op, int n) { b.op(op); b.pI8(n); };
	auto help = [&](const char* key) { b.op(0x0512); b.pShortStr(key); };
	one(0x09BD, 1); help("OWNER"); one(0x09B9, 0); wait();
	one(0x0A44, 1); wait();
	one(0x0A44, 0); wait();
	b.op(0x004E);
	const auto other = b.pos();
	b.op(0x03E6); b.op(0x0513); b.pShortStr("BLOCKED"); b.pI8(9);
	b.op(0x09BE); wait();
	help("OTHER"); wait();
	help("DENIED"); wait();
	b.op(0x09BE); one(0x09B9, 1); wait();
	b.op(0x0254); b.op(0x0253);
	one(0x00C0, 21); b.pI8(55); wait();
	b.op(0x0254);
	for (int pad = 0; pad < 2; ++pad) {
		one(0x0494, pad);
		for (int i = 0; i < 4; ++i) b.pLocal(4 * pad + i);
	}
	one(0x0441, 2); b.pLocal(8);
	one(0x0665, 100); b.pLocal(9);
	one(0x03F3, 2); b.pLocal(10); b.pLocal(11);
	one(0x02F8, 2); b.pLocal(12);
	one(0x02F9, 2); b.pLocal(13);
	one(0x0665, 99); b.pLocal(14);
	one(0x0441, -1); b.pLocal(15);
	one(0x00DD, 100); b.pI16(487); wait();
	one(0x0137, 2); b.pI16(487); wait();
	one(0x02F2, 100); b.pI8(7); wait();
	one(0x02F2, 99); b.pI8(-1); wait();
	for (int op : {0x020D, 0x0495}) { one(op, 2); wait(); }
	for (int op : {0x047A, 0x04A7, 0x04A9, 0x04AB, 0x04C8, 0x09AE}) { one(op, 100); wait(); }
	one(0x0602, 1); wait();
	one(0x0602, 99); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) == 0 && vm.startThread(other) == 1);
	const auto* t = vm.thread(1);
	auto tick = [&] {
		vm.update(16);
		assert(!t->faulted && !vm.thread(0)->faulted);
		return t->condResult;
	};
	assert(tick() && !vm.visibility().cars && !strcmp(vm.missionHud().help.key, "OWNER"));
	tick(); assert(!strcmp(vm.missionHud().help.key, "OTHER"));
	tick(); assert(!strcmp(vm.missionHud().help.key, "OTHER"));
	assert(!tick() && vm.visibility().cars);
	tick(); assert(host.clockH == 21 && host.clockM == 55);
	assert(tick() && host.clockH == 12 && host.clockM == 0);
	const int values[] = {-128, 128, 21, -42, 0, 0, 0, 0, 487, 7, 10, 80};
	for (int i = 0; i < 12; ++i) assert(t->locals[i].i == values[i]);
	assert(t->locals[12].f == -.6f && t->locals[13].f == .8f);
	assert(t->locals[14].i == -1 && t->locals[15].i == -1);
	for (bool expected : {true, true, false, true, true, false, false, true, false, true, false, true, false})
		assert(tick() == expected);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] minigame help ownership, sticks, clock, actor and vehicle queries");
}

static void testPlayerControls() {
	struct ControlHost : MockHost {
		bool playerHorn() override { return true; }
		bool playerRemote() override { return false; }
		bool playerClimbing() override { return true; }
		bool charInWater(int actor) override { return actor == 100 || actor == 1; }
		bool charSwimming(int actor) override { return actor == 1; }
		bool charEnteringCar(int actor) override { return actor == 101; }
		bool skipPressed() override { return true; }
		bool cutsceneSkipped() override { return false; }
		bool isButtonPressed(int pad, int id) override { return pad == 0 && id == 15; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto set = [&](int op, bool on) { b.op(op); b.pI8(0); b.pI8(on); };
	auto check = [&](int op, int id) { b.op(op); b.pI8(id); wait(); };
	auto toggle = [&](bool enable) {
		for (int op : {0x07CC, 0x082A, 0x0881, 0x0901, 0x0992}) set(op, enable);
		set(0x06AF, !enable);
		set(0x0330, !enable);
	};
	toggle(false);
	b.op(0x00E1); b.pI8(0); b.pI8(15); wait();
	set(0x01B4, false); check(0x09E7, 0); check(0x03EE, 0);
	set(0x01B4, true); check(0x09E7, 0);
	b.op(0x04D7); b.pI8(1); b.pI8(1); check(0x03EE, 0);
	b.op(0x04D7); b.pI8(1); b.pI8(0); check(0x03EE, 0);
	toggle(true); check(0x0122, 0);
	check(0x8241, 0); check(0x0A29, 0);
	check(0x04AD, 100); check(0x0965, 100); check(0x0965, 1);
	check(0x09DE, 101); check(0x09DE, 1);
	b.op(0x0800); wait(); b.op(0x08D0); wait(); b.op(0x056A); wait();
	toggle(false); b.op(0x00D8); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted);
		return vm.thread(tid)->condResult;
	};
	auto verify = [&](bool on) {
		const auto& c = vm.rules().controls;
		assert(c.enterExit == on && c.duck == on && c.jump == on && c.fire == on);
		assert(c.cycle == on && c.sprint == on && c.neverTired != on);
	};
	verify(true);
	assert(tick()); verify(false);
	for (bool expected : {false, false, true, false, true}) assert(tick() == expected);
	assert(tick()); verify(true);
	for (bool expected : {true, true, true, false, true, true, false, false, true, false})
		assert(tick() == expected);
	tick(); verify(true);
	assert(!vm.stats().stubbedOpcodes && !vm.stats().unknownOpcodes);
	puts("  [PASS] player controls, raw input, mission eligibility and actor state queries");
}

static void testActorMounts() {
	struct MountHost : MockHost {
		float cx = 10, heading = 0;
		bool dove = false;
		bool getCarPos(int h, float& x, float& y, float& z) override {
			x = cx; y = 20; z = 30;
			return h == 3;
		}
		void setCarHeading(int h, float angle) override { assert(h == 3); heading = angle; }
		float getCarHeading(int h) override { assert(h == 3); return heading; }
		void taskRecover(int actor, int op, bool front, float, float, int ms) override {
			assert(actor == 1 && !mounted && op == 0x06A5 && front && ms == 500);
			dove = true;
		}
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto attach = [&](int op, int parent) {
		b.op(op); b.pI8(1); b.pI8(parent); b.pF32(1); b.pF32(2); b.pF32(3);
		b.pI8(0); b.pF32(30);
		if (op == 0x06A7) b.pF32(20);
		b.pI8(0);
	};
	auto query = [&] {
		b.op(0x0A33); b.pI8(1); b.pGlobal(0);
		b.op(0x0A32); b.pI8(1); wait();
	};
	attach(0x0464, 3); query();
	b.op(0x0175); b.pI8(3); b.pF32(90);
	b.op(0x00A0); b.pI8(1); b.pGlobal(4); b.pGlobal(8); b.pGlobal(12);
	b.op(0x0173); b.pI8(1); b.pF32(160); wait();
	b.op(0x0887); b.pI8(1); b.pI8(2); b.pF32(10); wait();
	b.op(0x0465); b.pI8(1); query();
	attach(0x06A7, 3); attach(0x0464, 9); query();
	attach(0x04F4, 1); query();
	b.op(0x06A5); b.pI8(1); b.pI16(500); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(123, 1, 2, 3) == 1);
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto step = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	auto check = [&](int car) {
		step();
		assert(vm.globalInt(0) == car && vm.thread(tid)->condResult == (car != 0));
	};
	check(3); assert(host.px == 11 && host.py == 22 && host.pz == 33);
	host.cx = 15;
	step();
	assert(fabsf(vm.globalFloat(4)-13) < .001f && fabsf(vm.globalFloat(8)-21) < .001f);
	assert(host.phead == 120);
	step(); assert(host.phead == 270);
	check(0); assert(!host.mounted);
	check(3); vm.entityRemoved(scm::Parent::Car, 3); assert(!host.mounted);
	check(0); assert(host.mounted && host.px == 2 && host.py == 4 && host.pz == 6);
	step(); assert(host.dove && !host.mounted && !vm.stats().stubbedOpcodes);
	scm::ObjectPose local{};
	local.rotate(0,0,0);
	local.pos[0] = 1;
	assert(host.createObject(124, 0, 0, 0) == 2);
	using P = scm::Parent;
	assert(host.attachObject(1, P::Car, 3, local));
	assert(host.attachChar(1, P::Object, 1, local.pos, 0, 0));
	assert(host.attachObject(2, P::Char, 1, local));
	assert(!host.attachObject(1, P::Object, 2, local));
	assert(!host.attachChar(1, P::Object, 2, local.pos, 0, 0));
	host.cx = 40;
	host.updateAttachments();
	assert(fabsf(host.objects.get(2)->pos[1] - 23) < .001f && fabsf(host.px-40) < .001f);
	host.deleteObject(1);
	assert(!host.mounted);
	assert(host.attachChar(1, P::Car, 3, local.pos, 0, 0));
	vm.stopAllThreads();
	assert(!host.mounted);
}

static void testRecoveryTasks() {
	struct RecoveryHost : MockHost {
		int active = 0, starts = 0;
		bool upper = false;
		bool doesCharExist(int h) override { return h == 100; }
		bool isCharDead(int h) override { return h != 100; }
		void taskRecover(int actor, int op, bool front, float x, float y, int ms) override {
			assert(actor == 100 && !active);
			if (!starts) assert(op == 0x05BB && !front && x == 0 && y == 0 && ms == 800);
			else assert(op == 0x0673 && front && x == -1 && y == .5f && ms == -1);
			active = op;
			++starts;
		}
		void playAnimation(int actor, const scm::Animation& a) override {
			assert(actor == 100 && active == 0x05BB && a.task == 0x0A1A);
			assert(!strcmp(a.name, "handsup") && !strcmp(a.block, "ped"));
			assert(a.ms == 450 && a.loop && a.blend == 8 && !a.hold);
			upper = true;
		}
		int recoveryTask(int actor) override { assert(actor == 100); return active; }
		void taskClear(int actor) override { assert(actor == 100); active = 0; upper = false; }
	} host;
	Builder b;
	auto status = [&](int op) {
		b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(4);
		b.op(1); b.pI8(0);
	};
	b.op(0x0615); b.pGlobal(0);
	b.op(0x05BB); b.pI8(-1); b.pI8(0); b.pI16(800);
	b.op(0x0673); b.pI8(-1); b.pF32(-1); b.pF32(.5f); b.pI8(-1);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	b.op(0x0A1A); b.pI8(100); b.pShortStr("handsup"); b.pShortStr("ped");
	b.pF32(8); b.pI8(1); b.pI8(1); b.pI8(1); b.pI8(0); b.pI16(450);
	status(0x05BB); status(0x0618); status(0x0673); status(0x05BB);
	b.op(0x0687); b.pI8(100);
	status(0x0673); status(0x0618);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	auto tick = [&] { vm.update(16); return vm.globalInt(4); };
	assert(tick() == 1 && host.upper && host.starts == 1);
	assert(tick() == 1 && host.starts == 1);
	host.active = 0;
	assert(tick() == 1 && host.starts == 2);
	assert(tick() == 7 && host.active == 0x0673);
	assert(tick() == 7 && !host.upper && !host.active);
	assert(tick() == 7 && !vm.stats().stubbedOpcodes);
}

static void testActorActions() {
	struct ActionHost : MockHost {
		bool air = false, immediate = false, dead = false;
		scm::Animation body{};
		bool doesCharExist(int actor) override { return actor == 100 || actor == 101; }
		bool isCharDead(int actor) override { return !doesCharExist(actor) || (actor == 100 && dead); }
		void taskJump(int actor, bool flag) override { assert(actor == 100 && flag); air = true; }
		bool jumping(int actor) override { return actor == 100 && air; }
		bool inAir(int actor) override { return actor == 100 && air; }
		void taskDie(int actor, bool now) override {
			assert(actor == (now ? 101 : 100));
			if (now) immediate = true;
			else dead = true;
		}
		void toggleDuck(int actor, bool on) override { assert(actor == 100); body.task = on ? 0x04EB : 0; }
		void playAnimation(int actor, const scm::Animation& clip) override {
			assert(actor == 100 && !strcmp(clip.block, "ped"));
			body = clip;
		}
		float animationCommand(int actor, int op, const char*, float task) override {
			assert(actor == 100 && op == 0x062E);
			return task == body.task ? 1 : 7;
		}
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto task = [&](int op) { b.op(op); b.pI8(100); };
	b.op(0x0615); b.pGlobal(0);
	b.op(0x05BC); b.pI8(-1); b.pI8(1);
	b.op(0x05C5); b.pI8(-1); b.pI16(700);
	b.op(0x05C8); b.pI8(-1);
	b.op(0x0616); b.pGlobal(0);
	task(0x0618); b.pGlobal(0);
	task(0x062E); b.pI16(0x05BC); b.pGlobal(4); wait();
	task(0x0818); wait(); task(0x0597); wait(); wait(); wait();
	task(0x05BA); b.pI16(2000);
	task(0x04EB); b.pI8(1);
	task(0x062E); b.pI16(0x04EB); b.pGlobal(8);
	task(0x062E); b.pI16(0x05BA); b.pGlobal(12);
	task(0x0597); wait();
	task(0x04EB); b.pI8(0); b.op(0x8597); b.pI8(100); wait();
	task(0x05C3); wait();
	task(0x05BD); b.pI16(1200); wait();
	task(0x05BE); b.op(0x0762); b.pI8(101); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); };
	tick(); tick();
	assert(vm.thread(tid)->condResult && host.air && vm.globalInt(4) == 1 && !host.body.task);
	host.air = false;
	tick();
	assert(vm.thread(tid)->condResult && !strcmp(host.body.name, "DUCK_cower") && host.body.ms == 700);
	tick(); assert(host.body.task == 0x05C5);
	host.body = {};
	tick(); assert(!strcmp(host.body.name, "XPRESSscratch") && !host.body.loop);
	tick(); assert(vm.thread(tid)->condResult && host.body.task == 0x04EB);
	assert(vm.globalInt(8) == 6 && vm.globalInt(12) == 1);
	tick(); assert(vm.thread(tid)->condResult && !host.body.task);
	tick(); assert(!strcmp(host.body.name, "cower") && !host.body.loop);
	tick(); assert(!strcmp(host.body.name, "IDLE_tired") && host.body.loop && host.body.ms == 1200);
	tick(); assert(host.dead && host.immediate);
}

static void testLookTasks() {
	struct LookHost : MockHost {
		float dx = 0, dy = 0, dz = 0, elevation = 0;
		bool dead = false;
		int area = 0;
		int charArea(int h) override { return h == 1 ? area : 0; }
		bool passengerBusy(int h) override { return h==100; }
		bool isPlayerDead() override { return dead; }
		bool doesCharExist(int h) override { return h == 100 || h == 1; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		bool doesCarExist(int h) override { return h == 3; }
		int getCarHealth(int h) override { assert(h == 3); return 850; }
		int getCharHealth(int h) override { assert(h == 100); return 55; }
		bool getCarPos(int h, float& x, float& y, float& z) override {
			x = 5; y = 4; z = 0;
			return doesCarExist(h);
		}
		bool getCharPos(int h, float& x, float& y, float& z) override {
			x = h == 1 ? px : 1; y = 2; z = h == 1 ? elevation : 0;
			return doesCharExist(h);
		}
		void lookDirection(int h, float x, float y, float z) override { assert(h == 100); dx = x; dy = y; dz = z; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto status = [&](int op) { b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(0); wait(); };
	auto look = [&](int op, int id) { b.op(op); b.pI8(100); b.pI8(id); b.pI8(-1); status(op); };
	look(0x05BF, 1); wait();
	b.op(0x0647); b.pI8(100); status(0x05BF);
	look(0x05C0, 3); status(0x05C0);
	look(0x0655, 1);
	b.op(0x0108); b.pI8(1); status(0x0655);
	b.op(0x0615); b.pGlobal(4);
	b.op(0x06A9); b.pI8(-1); b.pF32(4); b.pF32(9); b.pF32(11); b.pI16(32);
	b.op(0x0616); b.pGlobal(4);
	b.op(0x0618); b.pI8(100); b.pGlobal(4);
	status(0x06A9); status(0x0618); status(0x0618);
	look(0x05BF, 100); look(0x05C0, 9);
	b.op(0x05BA); b.pI8(100); b.pI8(-1);
	look(0x05BF, 1); status(0x05BF);
	status(0x0633);
	b.op(0x0687); b.pI8(100); status(0x05BA);
	auto greater = [&](int op, int id, int hp) { b.op(op); b.pI8(id); b.pI16(hp); wait(); };
	greater(0x0184, 100, 54); greater(0x0184, 100, 55); greater(0x0185, 3, 849);
	greater(0x0185, 3, 850); greater(0x0185, 0, -1);
	b.op(0x0117); b.pI8(0); wait();
	b.op(0x8117); b.pI8(0); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(123, 9, 8, 0) == 1);
	int tid = vm.startThread(0);
	assert(tid >= 0);
	auto tick = [&] { vm.update(16); assert(!vm.thread(tid)->faulted); return vm.globalInt(0); };
	assert(tick() == 1 && host.dx == -1 && host.dy == 0);
	host.px = 7; host.elevation = 2;
	assert(tick() == 1 && host.dx == 6 && host.dz == 2);
	assert(tick() == 7 && host.dx == 0 && host.dz == 0);
	assert(tick() == 1 && host.dx == 4 && host.dy == 2);
	vm.entityRemoved(scm::Parent::Car, 3);
	assert(tick() == 7 && host.dx == 0 && host.dy == 0);
	assert(tick() == 1 && host.dx == 8 && host.dy == 6);
	assert(tick() == 7 && host.dx == 0 && host.dy == 0);
	assert(tick() == 1 && host.dx == 3 && host.dy == 7);
	assert(tick() == 1 && host.dx == 3);
	assert(tick() == 7 && host.dx == 0 && host.dy == 0);
	assert(tick() == 7 && tick() == 7);
	assert(tick()==1 && vm.standingStill(100) && host.dz==2);
	host.area=3;
	assert(tick()==7 && host.dz==0 && vm.standingStill(100));
	assert(tick()==7); // An unrelated vehicle transition is not TASK_LEAVE_ANY_CAR.
	assert(tick()==7 && !vm.standingStill(100));
	host.dead = true;
	for (bool expected : {true, false, true, false, false, true, false}) {
		tick();
		assert(vm.thread(tid)->condResult == expected);
	}
}

static void testPairedSocial() {
	struct Pair : scm::Host {
		float x=0,y=1;
		int area=0,walks=0;
		bool blocked=false, danger=false, walking=false;
		scm::Animation a[2]{};
		bool doesCharExist(int h) override { return h==100 || h==101; }
		bool isCharDead(int h) override { return !doesCharExist(h); }
		int charArea(int h) override { return h==101 ? area : 0; }
		bool getCharPos(int h,float& px,float& py,float& pz) override {
			px=h==101 ? x : 0; py=h==101 ? y : 0; pz=0; return doesCharExist(h);
		}
		float getCharHeading(int) override { return 0; }
		bool clearSight(const float*,const float*,int mask) override {
			assert(mask & scm::Sight::Cars); return !blocked;
		}
		bool socialReady(int h) override { return h!=101 || !danger; }
		void playAnimation(int h,const scm::Animation& c) override { a[h-100]=c; }
		bool animationLoaded(const char*) override { return true; }
		float animationCommand(int h,int op,const char*,float value) override {
			return op==0x062E && a[h-100].task==value ? 1 : 7;
		}
		void stopSocialClip(int h,int op) override {
			if (a[h-100].task==op) a[h-100]={};
		}
		void taskWalk(int,float,float,float,int,int,int) override { ++walks; walking=true; }
		bool walkActive(int,int) override { return walking; }
		void taskClear(int) override { walking=false; }
	} host;
	assert(host.spots(100,101,true));
	host.x=2; assert(!host.spots(100,101,true) && host.spots(100,101,false));
	host.x=0; host.area=1; assert(!host.spots(100,101,false));
	host.area=0; host.blocked=true; assert(!host.spots(100,101,false)); host.blocked=false;
	Builder b;
	b.op(0x0677); b.pI8(100); b.pI8(101); b.pI8(1); b.pI8(1);
	b.op(1); b.pI16(2100);
	b.op(0x0823); b.pI8(100); b.pI8(101); b.pF32(1); b.pI8(2);
	b.op(1); b.pI16(5000); b.op(0x004E);
	scm::Vm vm; vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false) && vm.startThread(0)>=0);
	vm.update(16);
	assert(!strcmp(host.a[0].name,"IDLE_chat") && !strcmp(host.a[1].name,"IDLE_stance"));
	vm.update(1800);
	assert(!strcmp(host.a[1].name,"IDLE_chat") && !strcmp(host.a[0].name,"IDLE_stance"));
	host.danger=true; vm.update(16); assert(!host.a[0].task && !host.a[1].task);
	host.danger=false; host.y=5; vm.update(400); assert(host.walks==1);
	host.y=7; vm.update(260); assert(host.walks==2);
	host.y=1; vm.update(16);
	assert(!host.walking && !strcmp(host.a[0].name,"hndshkca") && !strcmp(host.a[1].name,"hndshkcb"));
	host.blocked=true; vm.update(260); assert(!host.a[0].task && !host.a[1].task);
	puts("  [PASS] sight cone, paired chat, interruption, moving handshake and occlusion");
}

static void testSocialTasks() {
	struct SocialHost : MockHost {
		scm::Animation body{};
		int face = 0, starts = 0, turns = 0;
		bool scanned = false;
		bool doesCharExist(int id) override { return id == 100 || id == 1; }
		bool isCharDead(int id) override { return !doesCharExist(id); }
		bool getCharPos(int id, float& x, float& y, float& z) override {
			x = id == 100; y = z = 0;
			return doesCharExist(id);
		}
		void setCharHeading(int id, float deg) override { assert(id == 100 && deg == 90); ++turns; }
		void threatScanner(int id, bool foot, bool car, bool script) override {
			assert(id == 100 && foot && !car && script);
			scanned = true;
		}
		void playAnimation(int id, const scm::Animation& a) override {
			assert(id == 100 && !strcmp(a.block, "ped"));
			if (a.task == 0x0967) { assert(a.loop && !strcmp(a.name, "factalk")); face = a.ms; }
			else { body = a; ++starts; }
		}
		void stopFacialTalk(int id) override { assert(id == 100); face = 0; }
		float animationCommand(int id, int op, const char* name, float v) override {
			if (id==1 && op==0x062E) return 7;
			assert(id == 100);
			if (op == 0x062E) return body.task == v ? 1 : 7;
			if (op == 0x0611) return !strcmp(name, body.name);
			assert(false);
			return 0;
		}
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto task = [&](int op, int arg) { b.op(op); b.pI8(100); b.pI16(arg); };
	task(0x0688, 1); b.pI8(0); b.pI8(1);
	task(0x0677, 1); b.pI8(0); b.pI8(1);
	task(0x0967, 800); wait();
	b.op(0x0968); b.pI8(100);
	task(0x0A1D, 1); wait();
	task(0x0729, 1); task(0x0729, 1); wait();
	task(0x0729, 0); task(0x0729, 0); wait();
	b.op(0x0615); b.pGlobal(0);
	b.op(0x0729); b.pI8(-1); b.pI8(1);
	b.op(0x05C4); b.pI8(-1); b.pI16(1200);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	wait(); wait(); b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(host.scanned && !strcmp(host.body.name,"IDLE_stance") && host.face == 800 && host.body.task == 0x0677);
	vm.update(16);
	assert(!host.face && host.turns == 2 && host.body.task == 0x0A1D);
	vm.update(16);
	assert(host.starts == 3 && !strcmp(host.body.name, "phone_in"));
	vm.update(16);
	assert(host.starts == 4 && !strcmp(host.body.name, "phone_out"));
	vm.update(16); vm.update(16);
	assert(host.starts == 5 && !strcmp(host.body.name, "phone_in"));
	strcpy(host.body.name, "phone_talk");
	vm.update(16);
	assert(host.body.task == 0x05C4 && host.body.ms == 1200);
}

static void testDrivingPolicy() {
	assert(scm::cruiseSpeed(-1)==0 && scm::cruiseSpeed(15)>.29f && scm::cruiseSpeed(90)<.401f);
	const float closing=scm::followingSpeed(.3f,12,7,.2f,0,0,false);
	assert(closing>=0 && closing<scm::followingSpeed(.3f,12,7,.2f,.2f,0,false));
	assert(scm::followingSpeed(.3f,7,7,.2f,.2f,0,false)==0);
	assert(scm::followingSpeed(.3f,13,6,.2f,.2f,0,true)==.2f);
	assert(scm::followingSpeed(.3f,9,6,.2f,.2f,0,true)<.2f);
	assert(scm::followingSpeed(.3f,18,6,.2f,.2f,0,true)>.2f);
	scm::TempDrive t{};
	struct Pad { float steer,accel,brake,pitch,yaw; bool handbrake,horn; } pad{};
	t.set(20,750);
	t.controls(pad,.1f);
	assert(pad.steer==-1 && pad.accel==1);
	for (int i=0;i<18;++i) t.tick();
	t.controls(pad,.1f);
	assert(pad.steer==1 && pad.handbrake && pad.brake==1);
	t.set(11,1000);
	t.controls(pad,0);
	assert(t.phase==0 && pad.steer==1 && pad.accel==1);
	struct Monitor : MockHost {
		int attempts=0,warps=0;
		float position=0;
		bool isCarDead(int) override { return false; }
		bool getCarPos(int,float& x,float& y,float& z) override { x=position; y=z=0; return true; }
		void tryUnstick(int) override { ++attempts; }
		bool recoverCar(int,int n) override { assert(n==8); ++warps; return true; }
	} host;
	scm::CarCheck check{};
	check.watch(host,3,1,3000,scm::CarCheck::Stuck,12);
	check.tick(host,3,1499); assert(!host.attempts);
	check.tick(host,3,1); check.tick(host,3,250); assert(host.attempts==1 && !host.warps);
	host.position=2;
	check.tick(host,3,1500); assert(!host.warps);
	check.tick(host,3,1500); assert(host.attempts==2);
	check.tick(host,3,1500); assert(host.warps==1 && !check.stuck());
	puts("  [PASS] cruise, braking, convoy, temporary actions and pre-warp recovery");
}

static void testVehicleMissionTypes() {
	for (int m=0;m<=68;++m) {
		const int modes=int(scm::planeMission(m))+int(scm::heliMission(m))+
		                int(scm::formationMission(m))+int(scm::coordinateMission(m));
		assert(modes<=1);
		if (scm::parkingMission(m)) assert(scm::coordinateMission(m));
	}
	for (int i=0;i<4;++i) {
		assert(scm::formationSide(29+i)==scm::Escort(i));
		assert(scm::formationSide(65+i)==scm::Escort(i));
	}
	assert(scm::formationSide(52)==scm::Escort::Rear);
	assert(scm::heliMission(47) && scm::heliMission(58) && !scm::planeMission(58));
	assert(scm::planeMission(62) && !scm::heliMission(62));
	const float point[]={5,7}, boat[]={25,7};
	auto g=scm::boatGoal(boat,point,true,6);
	assert(g.x==21 && g.y==17 && g.speed==6);
	g=scm::boatGoal(point,point,false,6);
	assert(!g.speed && isfinite(g.x) && isfinite(g.y));
	puts("  [PASS] SCM mission families, escort sides and boat steering");
}

static void testPursuitSteering() {
	const float here[]={0,0,0}, north[]={0,1,0}, east[]={1,0,0};
	const float target[]={0,20,0}, velocity[]={.1f,0,0};
	const auto far=scm::pursuitGoal(15,here,target,north,velocity,8);
	const auto close=scm::pursuitGoal(16,here,target,north,velocity,8);
	assert(far.x==5 && close.x==2.5f && far.y==20);
	const auto block=scm::pursuitGoal(17,here,target,north,velocity,8);
	assert(block.y==26 && block.speed==8);
	const float front[]={0,26,0},near[]={0,15,0};
	assert(!scm::pursuitGoal(18,front,target,north,velocity,8).speed);
	assert(!scm::pursuitGoal(43,near,target,north,velocity,8).speed);
	assert(scm::pursuitGoal(24,here,target,north,velocity,8).speed==3);
	const auto braking=scm::escortGoal(scm::Escort::Rear,here,target,east,north,0,17);
	assert(braking.speed==3);
	float gap=12,side=0;
	bool opposite=false;
	const float cross[]={4,9,0}, closer[]={0,5,0};
	assert(!scm::inLane(here,north,east,cross,north,gap,side,opposite,5));
	assert(scm::inLane(here,north,east,cross,east,gap,side,opposite,5));
	assert(scm::inLane(here,north,east,closer,north,gap,side,opposite));
	assert(!scm::inLane(here,north,east,cross,east,gap,side,opposite,5) && gap==5);
	puts("  [PASS] pursuit lead, intercept, spacing, crossing and nearest blocker");
}

static void testDriveModes() {
	struct Driver : MockHost {
		int calls=0;
		int driverOf(int car) override { return car==3 ? 100 : 1; }
		void driveTo(int a,int car,float x,float y,float z,float speed,scm::DriveMode mode,int model,int style) override {
			assert(a==100 && car==3 && x==10 && y==20 && z==30);
			assert(int(mode)==calls);
			assert(speed==(calls<2 ? 8.f : 7.f));
			assert(model==(calls<2 ? -1 : 492) && style==(calls<2 ? -1 : 6));
			++calls;
		}
	} host;
	Builder b;
	auto point=[&]() { b.pF32(10); b.pF32(20); b.pF32(30); };
	for (int op : {0x00A7,0x02C2}) {
		b.op(op); b.pI8(3); point();
		b.op(op); b.pI8(4); point();
	}
	for (int mode : {2,3}) {
		b.op(0x05D1); b.pI8(100); b.pI8(3); point(); b.pF32(7); b.pI8(mode); b.pI16(492); b.pI8(6);
	}
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(host.calls==4);
	assert(scm::arrivalRadius(scm::DriveMode::Accurate)<scm::arrivalRadius(scm::DriveMode::Normal));
	puts("  [PASS] SCM vehicle destination modes and driver selection");
}

static void testTrafficTasks() {
	struct TrafficHost : MockHost {
		int active = 0, door = -1, steps = 0;
		bool frozen = false;
		bool doesCharExist(int a) override { return a == 100; }
		bool isCharDead(int a) override { return !doesCharExist(a); }
		void freezeChar(int a, bool value) override { assert(a == 100); frozen = value; }
		void openCarDoor(int car, int index) override { assert(car == 3); door = index; }
		void carIdle(int car) override { assert(car == 3 && active == 0x05D2); active = 0; }
		void taskDriveWander(int a, int car, float speed, int style) override {
			assert(a == 100 && car == 3 && speed == 7.5f && style == 2 && !steps);
			active = 0x05D2;
			++steps;
		}
		void taskBailout(int a, int car) override {
			assert(steps == 1 && a == 100 && car == 3 && !active);
			active=0x0622;
			++steps;
		}
		int recoveryTask(int actor) override { return actor==100 && active==0x0622 ? active : 0; }
		void taskLook(int a, int ms) override {
			assert(steps == 2 && a == 100 && ms == 800);
			active = 0x05C9;
			++steps;
		}
		void taskFlee(int a, int threat, float radius, int ms) override {
			assert(steps == 3 && a == 100 && threat == 1 && radius == 35 && ms == -1);
			active = 0x05DD;
			++steps;
		}
		bool walkActive(int a, int op) override { return a == 100 && op == active; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto freeze = [&](int a, int value) { b.op(0x04D7); b.pI8(a); b.pI8(value); };
	auto status = [&](int op, int out) { b.op(0x062E); b.pI8(100); b.pI16(op); b.pGlobal(out); };
	freeze(1, 1); freeze(100, 1);
	b.op(0x0657); b.pI8(3); b.pI8(2);
	b.op(0x0657); b.pI8(3); b.pI8(-1);
	b.op(0x0615); b.pGlobal(0);
	b.op(0x05D2); b.pI8(-1); b.pI8(3); b.pF32(7.5f); b.pI8(2);
	b.op(0x0622); b.pI8(-1); b.pI8(3);
	b.op(0x05C9); b.pI8(-1); b.pI16(800);
	b.op(0x05DD); b.pI8(-1); b.pI8(1); b.pF32(35.f); b.pI8(-1);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	status(0x05D2, 4); wait();
	freeze(1, 0); freeze(100, 0);
	b.op(0x00A9); b.pI8(3);
	status(0x05D2, 8); wait();
	status(0x0622,20); wait();
	status(0x0622,24); wait();
	status(0x05C9, 12); wait();
	wait();
	status(0x05DD, 16); wait();
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(host.door == 2 && host.frozen && vm.rules().playerFrozen && vm.globalInt(4) == 1);
	vm.update(16);
	assert(!host.frozen && !vm.rules().playerFrozen && vm.globalInt(8) == 7 && host.steps == 1);
	vm.update(16);
	vm.update(16);
	assert(host.steps==2 && vm.globalInt(20)==1 && vm.globalInt(24)==1);
	host.active=0;
	vm.update(16);
	assert(host.steps == 3 && vm.globalInt(12) == 1);
	vm.update(16);
	assert(host.steps == 3);
	host.active = 0;
	vm.update(16);
	assert(host.steps == 4 && vm.globalInt(16) == 1 && !vm.stats().unknownOpcodes);
	puts("  [PASS] freeze, open, wander, idle, immediate exit, look and flee in sequence");
}

static void testDriver() {
	struct DriverHost : MockHost {
		bool doesCharExist(int actor) override { return actor == 100 || actor == 101; }
		bool isCharDead(int actor) override { return !doesCharExist(actor); }
		int driver = 0, trips = 0, created = 0, removed = 0, area = 0;
		bool refuse = false;
		int randomCount=0;
		int randomPed(float,float,float,uint32_t) override { ++randomCount; return 100; }
		int vehicleArea(int) override { return 5; }
		int charArea(int) override { return area; }
		void setCharArea(int actor, int value) override { assert(actor == 100); area = value; }
		void deleteChar(int actor) override { assert(actor == 100); ++removed; }
		bool boarding = false, moving = false, automatic = false;
		bool getCarPos(int car, float& x, float& y, float& z) override {
			x = y = z = 0;
			return car == 3;
		}
		int createChar(int type, int model, float, float, float) override {
			assert(type == 4 && model == 7);
			++created;
			return 100;
		}
		int driverOf(int car) override { assert(car == 3); return driver; }
		void taskEnterDriver(int actor, int car, int timeout, bool instant) override {
			assert(actor == 100 && car == 3 && timeout == -1 && area == 5);
			if (refuse) return;
			driver = actor;
			boarding = !instant;
		}
		bool passengerBusy(int) override { return boarding; }
		void taskDrive(int actor, int car, float x, float y, float z, float speed) override {
			assert(!boarding && driver == actor && car == 3 && x == 21 && y == 22 && z == 23 && speed == 8);
			moving = true;
			++trips;
		}
		bool walkActive(int, int op) override { assert(op == 0x05D1); return moving; }
		void taskLeaveCar(int actor, int car) override {
			assert(!moving && actor == driver && car == 3);
			driver = 0;
		}
		void taskAnyMeans(int actor, float x, float y, float z, int mode, int car) override {
			assert(actor == 101 && x == 21 && y == 22 && z == 23 && mode == 4 && car == 3);
			automatic = true;
		}
	} host;
	Builder b;
	auto point = [&]() { for (int i = 21; i <= 23; ++i) b.pF32(i); };
	b.op(0x0129); b.pI8(3); b.pI8(4); b.pI8(7); b.pGlobal(4);
	b.op(0x0129); b.pI8(3); b.pI8(4); b.pI8(7); b.pGlobal(12);
	b.op(0x046C); b.pI8(3); b.pGlobal(8);
	b.op(0x05CD); b.pI8(100); b.pI8(3);
	b.op(0x0603); b.pI8(101); point(); b.pI8(4); b.pI8(3);
	b.op(0x0615); b.pGlobal(0);
	b.op(0x05CB); b.pI8(-1); b.pI8(3); b.pI8(-1);
	b.op(0x05D1); b.pI8(-1); b.pI8(3); point(); b.pF32(8); b.pI8(0); b.pI16(492); b.pI8(1);
	b.op(0x05CD); b.pI8(-1); b.pI8(3);
	b.op(0x0616); b.pGlobal(0);
	b.op(0x0618); b.pI8(100); b.pGlobal(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0) >= 0);
	vm.update(16);
	assert(host.automatic && vm.globalInt(4) == 100 && vm.globalInt(8) == 100);
	assert(vm.globalInt(12) == 0 && host.created == 1 && !host.removed);
	vm.update(16);
	vm.update(16);
	assert(host.boarding && !host.trips);
	host.boarding = false;
	vm.update(16);
	vm.update(16);
	assert(host.moving && host.driver == 100 && host.trips == 1);
	host.moving = false;
	vm.update(16);
	vm.update(16);
	assert(!host.driver && !vm.stats().unknownOpcodes);
	host.refuse = true;
	assert(!host.createDriver(3, 4, 7) && host.created == 2 && host.removed == 1);
	host.refuse=false;
	Builder random;
	random.op(0x0560); random.pI8(3); random.pGlobal(4);
	random.op(0x0560); random.pI8(3); random.pGlobal(8);
	random.op(1); random.pI8(0);
	random.op(0x072A); random.pI8(100); random.pI8(3);
	random.op(0x004E);
	assert(vm.openBuffer(random.buf.data(),random.pos(),1024,false));
	assert(vm.startThread(0)>=0);
	vm.update(16);
	assert(host.randomCount==1 && vm.globalInt(4)==100 && vm.globalInt(8)==0);
	host.driver=0;
	vm.update(16);
	assert(host.driver==100 && !host.boarding);
	puts("  [PASS] random and scripted drivers, vehicle choice, boarding, driving and exit");
}

static void testSeatCommands() {
	struct SeatHost : scm::Host {
		int seat=-1, exits=0, warps=0;
		bool busy=false, placed=false, fleeing=false, sliding=false;
		bool doesCharExist(int h) override { return h==100; }
		bool isCharDead(int h) override { return h!=100; }
		int passengerCapacity(int car) override { return car==3 ? 3 : 0; }
		int seatOccupant(int car,int idx) override {
			return car==3 && idx>=0 && idx==seat && !busy ? 100 : 0;
		}
		int carUsing(int actor) override { return actor==100 && seat>=0 ? 3 : 0; }
		bool passengerBusy(int actor) override { return actor==100 && busy; }
		void warpPassenger(int actor,int car,int idx) override {
			assert(actor==100 && car==3);
			seat=idx; busy=++warps==2;
		}
		void shuffleSeat(int actor,int car) override {
			assert(actor==100 && car==3 && seat==1 && !busy);
			sliding=true;
		}
		bool shuffling(int actor) override { return actor==100 && sliding; }
		void taskLeaveNow(int actor,int car) override {
			assert(actor==100 && car==3);
			seat=-1;
		}
		void setCharPos(int actor,float x,float y,float z) override {
			assert(actor==100 && seat==-1 && x==7 && y==-8 && z==9);
			placed=true;
		}
		void leaveAndFlee(int actor,int car,float x,float y,float z) override {
			assert(actor==100 && car==3 && seat==2 && x==7 && y==-8 && z==9);
			fleeing=true; seat=-1;
		}
		bool walkActive(int actor,int op) override { return actor==100 && op==0x05CF && fleeing; }
		void everyoneLeave(int car) override { assert(car==3); ++exits; }
	} h;
	Builder b;
	auto one=[&](int op,int arg){ b.op(op); b.pI8(arg); };
	auto pos=[&]{ b.pF32(7); b.pF32(-8); b.pF32(9); };
	auto wait=[&]{ one(1,0); };
	one(0x01EA,3); b.pGlobal(0);
	one(0x0431,3); b.pI8(3); wait();
	one(0x0430,100); b.pI8(3); b.pI8(1);
	one(0x01E9,3); b.pGlobal(4);
	one(0x0432,3); b.pI8(1); b.pGlobal(8);
	one(0x0431,3); b.pI8(1); wait();
	one(0x0362,100); pos();
	one(0x0431,3); b.pI8(1); wait();
	b.op(0x0615); b.pGlobal(12);
	one(0x072B,-1); b.pI8(3); b.pI8(1);
	one(0x0676,-1); b.pI8(3);
	one(0x05CF,-1); b.pI8(3); pos();
	b.op(0x0616); b.pGlobal(12);
	one(0x0618,100); b.pGlobal(12);
	one(0x0811,100); b.pGlobal(16);
	one(0x01E9,3); b.pGlobal(20);
	wait(); wait(); wait(); wait(); wait(); wait();
	one(0x068B,3);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&h);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	auto tick=[&] {
		vm.update(16);
		assert(!vm.thread(tid)->faulted && !vm.stats().stubbedOpcodes);
		return vm.thread(tid)->condResult;
	};
	assert(!tick() && vm.globalInt(0)==3);
	assert(!tick() && vm.globalInt(4)==1 && vm.globalInt(8)==100);
	assert(tick() && h.placed);
	tick();
	assert(h.busy && vm.globalInt(16)==3 && vm.globalInt(20)==0);
	tick(); assert(h.seat==1);
	h.busy=false;
	tick(); tick();
	assert(h.sliding && !h.fleeing && h.seat==1);
	h.sliding=false; h.seat=2;
	tick();
	assert(h.fleeing);
	h.fleeing=false;
	tick(); tick();
	assert(h.exits==1 && !vm.stats().activeThreads);
	puts("  [PASS] passenger queries, immediate warp, queued warp, shuffle, flee and collective exit");
}

static void testPassenger() {
	struct PassengerHost : MockHost {
		bool warped = false;
		void warpPassenger(int actor, int vehicle, int seat) override {
			assert(actor == 100 && vehicle == 3 && seat == 0);
			warped = true;
			car = vehicle;
		}
		bool getCarPos(int h, float& x, float& y, float& z) override {
			x = 5; y = 6; z = 7;
			return h == 3;
		}
		int created = 0;
		int createChar(int, int, float x, float y, float z) override {
			assert(x == 6.2f && y == 6 && z == 7);
			++created;
			return 100;
		}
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
	b.op(0x01C8); b.pI8(9); b.pI8(4); b.pI8(7); b.pI8(0); b.pGlobal(44);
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
	assert(host.created == 1 && vm.globalInt(44) == 0);
	assert(host.warped && vm.globalInt(36) == 100 && vm.globalInt(40) == 1);
	puts("  [PASS] scripted passenger creation, entry, car checks and exit");
}

static void testPropAndActorAnimations() {
	struct AnimHost : scm::Host {
		int releases = 0, played = 0;
		float x = 0, heading = 0;
		bool dead = false, dying = true;
		int bindObjectClip(int h, const char* name, const char* block) override {
			assert(h == 1 && !strcmp(name, "idle") && !strcmp(block, "ball"));
			return 60;
		}
		void releaseObjectClip(int h) override { assert(h == 1); ++releases; }
		void beatProximity(int off, int& time, int& type, int& index) override {
			assert(off == -1); time = -125; type = 4; index = 7;
		}
		bool doesCharExist(int h) override { return h == 100; }
		bool isCharDead(int) override { return dead; }
		bool getCharPos(int, float& a, float& b, float& c) override { a=x; b=c=0; return true; }
		void setCharPos(int, float a, float, float) override { x=a; }
		void setCharHeading(int, float h) override { heading=h; }
		void playAnimation(int actor, const scm::Animation& a) override {
			assert(actor == 100 && !strcmp(a.name,"wave") && !strcmp(a.block,"ped"));
			if (!played) assert(a.task == 0x088A && a.disableForce && !a.disableLockZ && a.lockX);
			if (played == 1) assert(a.task == 0x0804 && x == 1 && heading == 90 && a.ms == -1);
			if (played == 2) assert(a.task == 0x0829 && a.ms == 300 && a.hold);
			++played;
		}
		float animationCommand(int, int, const char*, float) override { return dying ? 1 : 7; }
		void taskDie(int actor, bool immediate) override { assert(actor == 100 && immediate); dead = true; }
	} host;
	Builder b;
	auto wait = [&] { b.op(1); b.pI8(0); };
	auto prop = [&](int op) { b.op(op); b.pI8(1); b.pShortStr("IDLE"); };
	auto clip = [&] { b.pShortStr("wave"); b.pShortStr("ped"); b.pF32(8); };
	auto flags = [&] { b.pI8(0); b.pI8(1); b.pI8(0); b.pI8(0); b.pI8(-1); };
	b.op(0x075A); b.pI8(1); b.pShortStr("idle"); b.pShortStr("ball"); b.pF32(4); b.pI8(0); b.pI8(1);
	prop(0x0836); b.pF32(2);
	prop(0x083A); b.pF32(.75f);
	prop(0x0837);
	b.op(0x0822); b.pI8(1);
	b.op(0x07B1); b.pI8(-1); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);
	b.op(0x088A); b.pI8(100); clip(); flags(); b.pI8(1); b.pI8(0);
	wait();
	prop(0x0839); b.pGlobal(12);
	b.op(0x0804); b.pI8(100); b.pF32(1); b.pF32(0); b.pF32(0); b.pF32(90); b.pF32(2);
	clip(); flags(); wait();
	prop(0x0837); wait();
	b.op(0x0829); b.pI8(100); clip(); b.pI16(300);
	b.op(0x0822); b.pI8(0);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(host.createObject(400,0,0,0) == 1);
	int t = vm.startThread(0, 0, "prop");
	assert(t >= 0);
	vm.update(16);
	assert(vm.camera().bumper && vm.thread(t)->condResult && host.played == 1);
	assert(vm.globalInt(0) == -125 && vm.globalInt(4) == 4 && vm.globalInt(8) == 7);
	vm.update(250);
	assert(vm.globalFloat(12) == .25f);
	host.deleteObject(1);
	assert(host.releases == 1 && host.createObject(401,0,0,0) == 1);
	vm.update(250);
	assert(!vm.thread(t)->condResult && host.x == .5f && host.played == 1);
	vm.update(250);
	assert(!vm.camera().bumper && host.played == 3 && !host.dead);
	vm.update(16);
	assert(!host.dead);
	host.dying = false;
	vm.update(16);
	assert(host.dead && !vm.stats().activeThreads && !vm.stats().unknownOpcodes);
	puts("  [PASS] object clip controls, beat window, bumper view, slide and named animations");
}

static void testSceneAndBeats() {
	struct SceneHost : MockHost {
		int explosions = 0, status = 0, pauses = 0;
		bool appended = false;
		bool explodeSceneCar(int car, bool effect, bool sound) override {
			assert(car == 5 && effect == (explosions == 0) && sound);
			return ++explosions == 1;
		}
		void appendSceneModel(const char* model, const char* anim) override {
			assert(!strcmp(model, "cssuit") && !strcmp(anim, "walk"));
			appended = true;
		}
		void sceneOffset(float* xyz) override { xyz[0] = -4.f; xyz[1] = 7.25f; xyz[2] = 2.f; }
		void preloadBeat(int id) override { assert(id == 13); status = 2; }
		void playBeat() override { assert(status == 2); status = 3; }
		int beatStatus() override { return status; }
		void pauseBeat(bool on) override { assert(status == 3 && on == (pauses == 0)); ++pauses; }
		void stopBeat() override { assert(pauses == 2); status = 0; }
	} host;
	Builder b;
	b.op(0x070C); b.pI8(5);
	b.op(0x08CB); b.pI8(5); b.pI8(0); b.pI8(0); b.pI8(1);
	b.op(0x08F0); b.pShortStr("cssuit"); b.pShortStr("walk");
	b.op(0x08D1); b.pGlobal(0); b.pGlobal(4); b.pGlobal(8);
	b.op(0x093D); b.pI8(1);
	b.op(0x0952); b.pI8(13);
	b.op(0x0953); b.pGlobal(12);
	b.op(0x0954);
	b.op(0x0991); b.pI8(1);
	b.op(0x0953); b.pGlobal(16);
	b.op(0x0991); b.pI8(0);
	b.op(0x0955);
	b.op(0x0953); b.pGlobal(20);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	assert(vm.startThread(0, 0, "scene") >= 0);
	vm.update(16);
	assert(!vm.stats().activeThreads && !vm.stats().unknownOpcodes);
	assert(host.explosions == 2 && host.appended && vm.camera().cinema && vm.rules().presentation.shakeMs);
	assert(vm.globalFloat(0) == -4 && vm.globalFloat(4) == 7.25f && vm.globalFloat(8) == 2);
	assert(vm.globalInt(12) == 2 && vm.globalInt(16) == 3 && vm.globalInt(20) == 0 && host.pauses == 2);
	puts("  [PASS] scene vehicles, cast, offset, cinema camera and beat tracks");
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
	assert(strcmp(vm.missionHud().small.key, "INT_01") == 0);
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

static void testBackgroundStreams() {
	const char* archive="game/data/script/script.img";
	const char* main="game/data/script/main.scm";
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openFile(main) && vm.openScriptImg(archive));
	const auto h=vm.header();
	assert(h.numStreamed==79 && vm.isStreamMetadata(78));
	assert(vm.startStreamedScript(78)<0 && vm.startStreamedScript(79)<0);
	// Exercise every stock entry independently. AAA is a data record.
	for (int id=0;id<78;++id) {
		const int t=vm.startStreamedScript(id);
		assert(t>=0);
		vm.update(0,1);
		assert(!vm.thread(t)->faulted);
		vm.stopAllThreads();
		vm.unloadStreamedScript(id);
	}
	const int first=vm.startStreamedScript(7);
	assert(first>=0);
	vm.update(0,1);
	assert(!strcmp(vm.thread(first)->name,"arcade"));
	assert(!vm.openScriptImg(archive));
	assert(vm.startStreamedScript(7)>=0);
	vm.unloadStreamedScript(7);
	vm.terminateByName("stream");
	assert(vm.isStreamedScriptLoaded(7));
	vm.terminateByName("arcade");
	assert(!vm.isStreamedScriptLoaded(7));

	// Four live scripts cannot evict each other. A fresh request cancels
	// deferred removal even if the original owner stops afterwards.
	for (int id=0;id<scm::MAX_STREAM_SLOTS;++id) assert(vm.startStreamedScript(id)>=0);
	assert(vm.startStreamedScript(7)<0);
	vm.unloadStreamedScript(0);
	assert(vm.loadStreamedScript(0));
	vm.unloadStreamedScript(1);
	vm.stopAllThreads();
	assert(vm.isStreamedScriptLoaded(0) && !vm.isStreamedScriptLoaded(1));
	assert(vm.openScriptImg(archive) && !vm.isStreamedScriptLoaded(0));
	for (int i=0;i<scm::MAX_THREADS;++i) assert(vm.startStreamedScript(7)>=0);
	assert(vm.startStreamedScript(8)<0 && !vm.isStreamedScriptLoaded(8));
	vm.terminateByName("stream");
	assert(vm.startStreamedScript(8)>=0);
	vm.stopAllThreads();

	// A missing declaration cannot fall through to the same numbered
	// archive entry. Truncating a script must hide its sector padding.
	std::vector<uint8_t> data(h.fileSize);
	FILE* f=fopen(main,"rb");
	assert(f && fread(data.data(),1,data.size(),f)==data.size());
	fclose(f);
	auto* rec=data.data()+h.seg3Streamed+16+7*28;
	rec[0]='?';
	assert(vm.openBuffer(data.data(),data.size(),0,true) && vm.openScriptImg(archive));
	assert(!vm.loadStreamedScript(7));
	rec[0]='A';
	memset(rec+24,0,4);
	rec[24]=1;
	const int bad=vm.startStreamedScript(7);
	assert(bad>=0);
	vm.unloadStreamedScript(7);
	vm.update(0,1);
	assert(vm.thread(bad)->faulted && !vm.thread(bad)->active && !vm.isStreamedScriptLoaded(7));
	vm.shutdown();
}

static void testRealMainScm() {
	MockHost host;
	scm::Vm vm;
	vm.setHost(&host);
	const char* path = "game/data/script/main.scm";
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
	const bool hasImg = vm.openScriptImg("game/data/script/script.img");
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
// Use the converted packs for vehicle branches in the mission startup audit.
struct AuditVehicles {
	std::map<int, uint8_t> types;
	std::set<int> packed;
	AuditVehicles() {
		FILE* pack = fopen("nitrofs/models/gta3.dspk", "rb");
		FILE* vehicles = fopen("nitrofs/data/vehicles.dveh", "rb");
		ds::PackHeader ph{};
		ds::VehHeader vh{};
		if (pack && vehicles && fread(&ph, sizeof ph, 1, pack) && fread(&vh, sizeof vh, 1, vehicles) &&
		    !fseek(vehicles, vh.vehOffset, SEEK_SET)) {
			std::set<uint32_t> hashes;
			ds::PackEntry entry{};
			for (unsigned i = 0; i < ph.count && fread(&entry, sizeof entry, 1, pack); ++i) hashes.insert(entry.hash);
			ds::VehInfo v{};
			for (int i = 0; i < vh.numVehicles && fread(&v, sizeof v, 1, vehicles); ++i) {
				types[v.modelId] = v.type;
				char file[32];
				snprintf(file, sizeof file, "%.24s.dff", v.model);
				if (hashes.count(ds::fnv1a(file))) packed.insert(v.modelId);
			}
		}
		if (pack) fclose(pack);
		if (vehicles) fclose(vehicles);
	}
};

static void testVehicleModelTypes() {
	struct Host final : scm::Host {
		AuditVehicles data;
		uint8_t vehicleType(int id) override { return data.types.at(id); }
	} host;
	FILE* f = fopen("nitrofs/data/vehicles.ide", "r");
	if (!f || host.data.types.empty()) {
		if (f) fclose(f);
		puts("  [SKIP] vehicle IDE checks require converted assets");
		return;
	}
	Builder b;
	std::vector<bool> expected;
	auto check = [&](int id, const char* type) {
		for (auto query : {std::pair{0x081E,"boat"}, {0x081F,"plane"}, {0x0820,"heli"}, {0x0A01,"car"}}) {
			b.op(query.first); b.pI16(id); b.op(1); b.pI8(0);
			expected.push_back(!strcasecmp(type,query.second));
		}
	};
	char line[512], type[32];
	int id;
	while (fgets(line,sizeof line,f)) {
		for (char* c=line; *c; ++c) if (*c==',') *c=' ';
		if (sscanf(line," %d %*s %*s %31s",&id,type)==2 && host.data.types.count(id))
			check(id,type);
	}
	fclose(f);
	assert(expected.size()==4*host.data.types.size());
	host.data.types[900]=vehdata::VEH_FPLANE;
	host.data.types[901]=vehdata::VEH_FHELI;
	check(900,"f_plane"); check(901,"f_heli");
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
	const int tid=vm.startThread(0);
	assert(tid>=0);
	for (bool result : expected) {
		vm.update(16);
		assert(!vm.thread(tid)->faulted && vm.thread(tid)->condResult==result);
	}
	printf("  [PASS] vehicle IDE and synthetic subtype queries (%zu)\n",expected.size());
}

struct MissionHost : MockHost {
	// Startup traces simulate one successful load per VM service tick.
	std::set<int> loaded;
	int requestModel(int id) override { loaded.insert(id); return 0; }
	bool modelResident(int id) override { return loaded.count(id)!=0; }
	void releaseModel(int id,int) override { loaded.erase(id); }
	static const AuditVehicles& vehicles() { static const AuditVehicles data; return data; }
	bool modelDefined(int id) override { return vehicles().types.count(id) != 0; }
	bool modelInArchive(int id) override { return vehicles().packed.count(id) != 0; }
	uint8_t vehicleType(int id) override {
		const auto& types = vehicles().types;
		const auto found = types.find(id);
		return found == types.end() ? (uint8_t)vehdata::VEH_UNKNOWN : found->second;
	}
	// Assume immediate completion in startup traces. ARM9 tests exercise the queue.
	carrec::Bank recordings{};
	~MissionHost() override { recordings.reset(*this); }
	void* allocBytes(size_t n) override { return malloc(n); }
	void freeBytes(void* p) override { free(p); }
	void requestRecording(int id) override {
		recordings.request(id);
		for (int i = 0; i < 48 && recordings.find(id) && !recordings.loaded(id); ++i)
			recordings.service(*this, "nitrofs/data/paths/carrec.img");
	}
	bool recordingLoaded(int id) override { return recordings.loaded(id); }
	void removeRecording(int id) override { recordings.remove(*this, id); }
	std::set<std::string> blocks;
	void requestAnimation(const char* name) override { blocks.insert(name); }
	bool animationLoaded(const char* name) override { return blocks.count(name) != 0; }
	void removeAnimation(const char* name) override { blocks.erase(name); }
	bool deadCar = false, deadPed = false;
	int chars = 0, cleanups = 0;
	bool ryderModel = false;
	bool special[11]{};
	bool specialLoaded(int slot) override { return slot >= 1 && slot <= 10 && special[slot]; }
	void unloadSpecialCharacter(int slot) override {
		if (slot >= 1 && slot <= 10) special[slot] = false;
	}
	void loadSpecialCharacter(int slot, const char* name) override {
		if (slot >= 1 && slot <= 10) special[slot] = *name != 0;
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
	if (!vm.openFile("game/data/script/main.scm")) return;
	assert(vm.openScriptImg("game/data/script/script.img"));
	if (runMain) {
		assert(vm.startThread(vm.header().mainEntry, 0, "main") >= 0);
		for (int i = 0; i < 120; ++i) vm.update(33, 128);
		assert(vm.globalFloat(0x238) == 2473.53f && vm.globalFloat(0x23c) == -1690.21f);
		assert(vm.globalFloat(0x240) == 13.f);
		vm.stopAllThreads(); // Keep MAIN globals, isolate the forced mission launch.
		const auto& points = vm.restarts();
		assert(points.hospital.count == 8 && points.police.count == 7);
		const auto* hospital = points.hospital.nearest(2495, -1664, 0);
		const auto* police = points.police.nearest(2495, -1664, 0);
		assert(hospital && fabsf(hospital->x - 2027.77f) < .01f);
		assert(police && fabsf(police->x - 1550.68f) < .01f);
		const auto* vegas = points.hospital.nearest(1580, 1770, 2);
		assert(vegas && fabsf(vegas->x - 1578.446f) < .01f);
		assert(points.hospital.nearest(1580, 1770, 1) != vegas);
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

// Every entry gets a fresh host and VM. Only paths reached during these
// bounded startup ticks count. A script that waits or exits is not a pass.
static void testZeroCamera() {
	MissionHost host;
	scm::Vm vm;
	vm.setHost(&host);
	if (!vm.openFile("game/data/script/main.scm") || !vm.openScriptImg("game/data/script/script.img")) return;
	const int tid = vm.startMission(73);
	assert(tid >= 0);
	// Mission 73 first streams five models, one acquisition per tick.
	for (int i = 0; i < 15 && !vm.camera().move.running(); ++i) vm.update(16);
	assert(!vm.thread(tid)->faulted);
	auto camera = vm.camera();
	assert(camera.move.duration == 5000 && camera.track.duration == 5000);
	assert(camera.move.persist && camera.track.persist && camera.move.ease && camera.track.ease);
	scm::CameraView view;
	camera.tick(2500);
	camera.apply(view);
	assert(fabsf(view.eye[0]+2277.245f)<0.02f && fabsf(view.target[1]-48.76f)<0.02f);
	camera.tick(2500);
	camera.tick(16);
	camera.apply(view);
	assert(!camera.move.running() && !camera.track.running());
	assert(fabsf(view.eye[1]-50.31f)<0.02f && fabsf(view.target[2]-35.67f)<0.02f);
	vm.stopAllThreads();
	assert(!vm.camera().active());
	printf("  [PASS] ZERO2 camera midpoint, held endpoints and reset\n");
}

static int auditScripts() {
	struct AuditHost : MissionHost {
		std::map<uint16_t, unsigned> calls;
		void onStubbedOpcode(uint16_t op) override { ++calls[op]; }
	};
	std::map<uint16_t, unsigned> calls, entries;
	unsigned missions = 0, streams = 0, metadata = 0, failed = 0, faults = 0, total = 0;
	for (unsigned i = 0; i <= missions + streams; ++i) {
		AuditHost host;
		scm::Vm vm;
		vm.setHost(&host);
		if (!vm.openFile("game/data/script/main.scm") ||
		    !vm.openScriptImg("game/data/script/script.img")) return 1;
		missions = vm.header().numMissions;
		if (!i) {
			uint8_t table[3500];
			if (!vm.indexPickups(table, sizeof table)) return 1;
		}
		streams = vm.header().scriptImgEntries;
		const bool streamed = i > missions;
		const unsigned id = streamed ? i - missions - 1 : i ? i - 1 : 0;
		const char* kind = streamed ? "stream" : i ? "mission" : "main";
		if (streamed && vm.isStreamMetadata(id)) {
			printf("stream %u metadata\n", id);
			++metadata;
			continue;
		}
		const int tid = streamed ? vm.startStreamedScript(id) : i ? vm.startMission(id)
		                         : vm.startThread(vm.header().mainEntry, 0, "main");
		if (tid < 0) {
			printf("%s %u unavailable\n", kind, id);
			++failed;
			continue;
		}
		for (int tick = 0; tick < 10; ++tick) vm.update(16, 256);
		const auto& s = vm.stats();
		bool fault = s.unknownOpcodes != 0;
		for (int j = 0; j < scm::MAX_THREADS; ++j) fault |= vm.thread(j)->faulted;
		faults += fault;
		total += s.stubbedOpcodes;
		printf("%s %u %.8s commands=%u active=%u fault=%d unknown=%u fallback=%u",
		       kind, id, vm.thread(tid)->name, s.commandsExecuted, s.activeThreads, fault,
		       s.unknownOpcodes, s.stubbedOpcodes);
		for (auto [op, count] : host.calls) {
			calls[op] += count;
			++entries[op];
			printf(" %04X=%u", op, count);
		}
		puts("");
	}
	for (auto [op, count] : calls) printf("fallback %04X entries=%u calls=%u\n", op, entries[op], count);
	printf("main=1 missions=%u streams=%u metadata=%u unavailable=%u faulted=%u fallbackIDs=%zu calls=%u\n",
	       missions, streams, metadata, failed, faults, calls.size(), total);
	return failed || faults ? 2 : 0;
}

static void traceStartup(int mission) {
	struct TraceHost : MissionHost {
		std::map<uint16_t, unsigned> calls;
		void onStubbedOpcode(uint16_t op) override { ++calls[op]; }
	} host;
	scm::Vm vm;
	vm.setHost(&host);
	if (!vm.openFile("game/data/script/main.scm") ||
	    !vm.openScriptImg("game/data/script/script.img")) {
		fprintf(stderr, "SCM trace requires main.scm and script.img in game/data/script/\n");
		exit(1);
	}
	const int tid = mission < 0 ? vm.startThread(vm.header().mainEntry, 0, "main") : vm.startMission(mission);
	assert(tid >= 0);
	bool introText = false;
	for (int tick = 0; tick < 10; ++tick) {
		vm.update(16, 256);
		const auto& text = vm.textCommands();
		if (mission == 2 && text.count == 3) {
			assert(!strcmp(text.lines[0].key, "LOAD_01") && !strcmp(text.lines[1].key, "LOAD_03"));
			assert(!strcmp(text.lines[2].key, "LOAD_04") && text.lines[2].y == 220);
			assert(text.lines[0].style.centre && text.lines[0].x == 320);
			introText = true;
		}
	}
	if (mission == 2) assert(introText);
	const scm::Stats& stats = vm.stats();
	const scm::Thread& entry = *vm.thread(tid);
	printf("%s commands=%u stubbed=%u distinct=%zu unknown=%u active=%u entryFaulted=%d\n",
	       entry.name, stats.commandsExecuted, stats.stubbedOpcodes, host.calls.size(),
	       stats.unknownOpcodes, stats.activeThreads, entry.faulted);
	for (const auto& call : host.calls) printf("  0x%04X %u\n", (unsigned)call.first, call.second);
}

static void testSceneStreaming() {
	struct Host : scm::Host {
		uint32_t ticket = 0;
		int collisions = 0, loads = 0, cancelled = 0;
		void requestCollision(float x, float y) override {
			assert(x == 23 && y == -45);
			++collisions;
		}
		void loadScene(float x, float y, float z) override {
			assert(!ticket && x == 23 && y == -45 && z == 12);
			ticket = ++loads;
		}
		void loadSceneInDirection(float x, float y, float z, float a) override {
			assert(a == 90);
			loadScene(x,y,z);
		}
		uint32_t loadingScene() const override { return ticket; }
		void cancelScene(uint32_t id) override {
			assert(ticket == id);
			ticket = 0;
			++cancelled;
		}
	} host;
	Builder b;
	auto xy = [&] { b.pF32(23); b.pF32(-45); };
	b.op(0x03AF); b.pI8(0);
	b.op(0x04E4); xy();
	b.op(0x03CB); xy(); b.pF32(12);
	b.op(0x03AF); b.pI8(1);
	b.op(0x004E);
	const auto other = b.pos();
	b.op(0x04E4); b.pF32(NAN); b.pF32(1);
	b.op(0x04E4); xy();
	b.op(0x0A0B); xy(); b.pF32(12); b.pF32(90);
	b.op(0x004E);
	scm::Vm vm;
	vm.setHost(&host);
	assert(vm.openBuffer(b.buf.data(), b.pos(), 1024, false));
	const int a = vm.startThread(0), c = vm.startThread(other);
	assert(a >= 0 && c >= 0);
	vm.update(16);
	vm.update(16);
	assert(!vm.rules().streaming && host.collisions == 2 && host.loads == 1);
	assert(vm.thread(a)->sceneTicket == 1 && vm.thread(c)->active);
	host.ticket = 0;
	vm.update(16);
	assert(vm.rules().streaming && !vm.thread(a)->active && vm.thread(c)->sceneTicket == 2);
	vm.stopAllThreads();
	assert(!host.ticket && host.cancelled == 1);

	ds::WorldHeader h{};
	h.gridW = h.gridH = 3;
	h.sectorSize = 50;
	world::SceneSearch q{};
	assert(!q.start(h,-1,50,0,false));
	assert(q.start(h,75,75,0,false,90,true));
	ds::WorldInstance in{};
	in.pos[1] = 75*4096;
	in.pos[0] = 43*4096;
	in.model = 1;
	q.consider(in,0);
	in.pos[0] = 107*4096;
	in.model = 2;
	q.consider(in,0);
	assert(q.count == 2 && q.candidates[0].model == 1 && q.candidates[0].key == 0);
	in.pos[0] = 75*4096;
	q.consider(in,0);
	assert(q.count == 2 && q.candidates[1].key == 0 && q.contains(1) && !q.contains(3));
	in.pos[2] = 200*4096;
	in.model = 3;
	q.consider(in,0);
	assert(q.count == 2);
	assert(q.start(h,75,75,0,true));
	q.consider(in,0);
	assert(q.count == 1);

	// Optional integration check against the converted Ganton placements.
	if (auto* f = fopen("nitrofs/data/world.dwld","rb")) {
		assert(fread(&h,sizeof h,1,f) == 1);
		assert(q.start(h,2495,-1687,13,false));
		ds::WorldInstance buf[world::SceneSearch::Batch];
		int steps = 0;
		while (q.scanning()) {
			assert(++steps < 120);
			assert(q.scan(f,h,buf,[&](auto& inst) {
				if (!inst.area) q.consider(inst,0);
			}));
		}
		fclose(f);
		assert(q.count > 0);
		for (int i=0; i<q.count; ++i) {
			assert(!i || q.candidates[i-1].key <= q.candidates[i].key);
			for (int j=0; j<i; ++j) assert(q.candidates[i].model != q.candidates[j].model);
		}
	}
	printf("  [PASS] scene streaming\n");
}

static void testJumpAndTextDraw() {
    struct Host : scm::Host {
        unsigned clicked=0,sent=0;
        void networkChat(const char* line) override {
            assert(!strcmp(line,"07 xyz"));
            ++sent;
        }
        int special=0;
        void setNetworkAction(unsigned action) override { special=int(action); }
        int networkAction(unsigned id) override { return id==5 ? special : -1; }
        bool tuned=false;
        void networkTuning(const scm::Param* args) override {
            tuned=args[0].i==1750 && args[1].i==4 && args[2].i==1 && args[3].i==3;
        }
        void clickTextDraw(unsigned id) override { clicked=id; }
    } host;
    Builder b;
    b.op(0x0814);
    for (int i=1;i<=15;i++) b.pF32(float(i));
    b.pI16(550);
    b.op(0x0AF9); b.pShortStr("%n"); b.pI8(7); b.u8(0);
    b.op(0x0AF9); b.pShortStr("%02d %s"); b.pI8(7); b.pShortStr("xyz"); b.u8(0);
    b.op(0x0AFD); b.pI8(25);
    b.op(0x0B62); b.pI8(5); b.pGlobal(200);
    b.op(0x0B62); b.pI8(6); b.pGlobal(204);
    b.op(0x0BCA); b.pI16(2050);
    b.op(0x0AFC); b.pI16(1750); b.pI16(4); b.pI16(1); b.pI16(3);
    b.op(0x004E);
    scm::Vm vm;
    vm.setHost(&host);
    assert(vm.openBuffer(b.buf.data(),b.pos(),1024,false));
    assert(vm.startThread(0)>=0);
    vm.update(16);
    assert(vm.events.jumpCount==1 && vm.events.jumps[0].reward==550);
    for (int i=0;i<15;i++) assert(vm.events.jumps[0].xyz[i]==8*(i+1));
    assert(vm.globalInt(200)==25 && vm.globalInt(204)==0);
    assert(host.clicked==2050 && host.tuned && host.sent==1);
}

static void testReviewQueries() {
    Builder b;
    b.op(0x03e5); b.pShortStr("GAN");
    b.op(0x0707); b.pI32(0);
    b.op(0x0701);
    b.op(0x004e);
    scm::Vm vm;
    assert(vm.openBuffer(b.buf.data(),b.pos(),128));
    int t=vm.startThread(0);
    assert(t>=0);
    vm.update(0,2);
    assert(vm.thread(t)->skipArmed && !strcmp(vm.missionHud().help.key,"GAN"));
    vm.update(3999,1);
    assert(!vm.thread(t)->skipArmed && vm.missionHud().help.active());
    vm.update(1);
    assert(!vm.missionHud().help.active() && !vm.thread(t)->faulted);

    Builder q;
    for (int i=0;i<3;++i) {
        q.op(0x08ab); q.pI8(0);
        q.op(0x0926); q.pI8(0); q.pGlobal(0);
    }
    assert(vm.openBuffer(q.buf.data(),q.pos(),128));
    t=vm.startThread(0);
    assert(t>=0);
    auto check=[&](bool loaded,int instances) {
        vm.update(0,2);
        assert(!vm.thread(t)->faulted && vm.thread(t)->condResult==loaded);
        assert(vm.globalInt(0)==instances && !vm.stats().stubbedOpcodes);
    };
    check(false,0);
    assert(vm.openScriptImg("game/data/script/script.img"));
    assert(vm.loadStreamedScript(0));
    check(true,0);
    assert(vm.startStreamedScript(0)>=0 && vm.startStreamedScript(0)>=0);
    check(true,2);
}

#ifdef SCM_TEST_COVERAGE
namespace scm { extern bool observed[0xA4F]; }
static void testGameplayReview() {
    testRecordsClockAndHealthCare();
    testDeathArrest();
    testScriptMathAndClock();
    testPadSaveAndDebugView();
    testActorMovementAndGroup();
    testStreetVisits();
    testConversation();
    testRemoteAndFireOpcodes();
    testAimOrders();
    testCombatOpcodes();
    testPresentation();
    testTripSkip();
    testShopPrices();
    testFrenzyAndPopulation();
    testInventoryCommands();
    testSinglePlayerCommands();
    testSystemCommands();
    testPlacementCommands();
    testDeckAndCheckpointCommands();
    testWorldTrafficCommands();
    testTrafficAndUpgrades();
    testPathRequestsAndVehicles();
    testMissionActorAndCarCommands();
    testFireAndParticles();
    testMissionHud();
    testDeferredSequence();
    testNpcMovementCommands();
    testRoadRoutes();
    testCreditsAndWorldPresentation();
    testScriptEffects();
    testSequences();
    testFacingSequence();
    testNestedSequences();
    testGroups();
    testTraffic();
    testLoadedCarSelection();
    testTextCommands();
    testDamageCauses();
    testRestarts();
    testMinigameAndVehicles();
    testPlayerControls();
    testRecoveryTasks();
    testActorActions();
    testLookTasks();
    testSocialTasks();
    testTrafficTasks();
    testDriver();
    testSeatCommands();
    testVerticalMission();
    testReviewQueries();
    for (unsigned i=0;i<0xA4F;++i) if (scm::observed[i]) printf("EXEC %04X\n",i);
}
#endif

int main(int argc, char** argv) {
#ifdef SCM_TEST_COVERAGE
    if (argc==2 && !strcmp(argv[1],"--review")) { testGameplayReview(); return 0; }
#endif
    testMissionResult();
    testReviewQueries();
    testJumpAndTextDraw();
	if (argc == 2 && !strcmp(argv[1], "--audit")) return auditScripts();
	if (argc == 2 && !strcmp(argv[1], "--trace")) {
		for (int mission : {-1, 2, 11, 12}) traceStartup(mission);
		return 0;
	}
	printf("Running SCM VM host tests...\n");
	testSceneStreaming();
	testPropAndActorAnimations();
	testSceneAndBeats();
	testCoreLanguage();
	testAngledAreas();
	testPlayerAndMotionQueries();
	testMissionSwitches();
	testRemoteAndFireOpcodes();
	testAimOrders();
	testCombatOpcodes();
	testRailBoat();
	testPresentation();
	testTripSkip();
	testShopPrices();
	testShopPurchases();
	testShoppingPanels();
	testCarryAndPropQueries();
	testHoists();
	testBeamQueriesAndHelicopters();
	testVehicleLinksAndSearchlights();
	testSightAndPhotos();
	testVehicleTuning();
	testRemainingStockCommands();
	testFrenzyAndPopulation();
	testAircraftAndBuildingCommands();
	testAreaAndVehicleCommands();
	testWorldEffectsCommands();
	testInventoryCommands();
	testSwimDepth();
	testSinglePlayerCommands();
	testSystemCommands();
	testPlacementCommands();
	testActorCommands();
	testDeckAndCheckpointCommands();
	testWorldTrafficCommands();
	testTrafficAndUpgrades();
	testPathRequestsAndVehicles();
	testTrainPathsAndDisplay();
	testMissionActorAndCarCommands();
	testDriverAndAudioPolicies();
	testFireAndParticles();
	testScriptPlacementsAndGroups();
	testCityAndPlayerCommands();
	testGatePair();
	testFreeRoamServices();
	testFoodVendor();
	testMapVending();
	testWorldEvents();
	testWorldPickups();
	testVehicleCommands();
	testExactTeleports();
	testActorMotion();
	testMarkerAndHudCommands();
	testScriptRadar();
	testMissionHud();
	testRecordsClockAndHealthCare();
	testDeathArrest();
	testFailCurrentMission();
	testScriptMathAndClock();
	testPadSaveAndDebugView();
	testGangWarAndPedPolicies();
	testPlaneOrdersAndVehicleParts();
	testProgressZonesAndStunts();
	testExtendedMessages();
	testActorMovementAndGroup();
	testStreetVisits();
	testMapPointAndBrain();
	testSpeechAndSocialTasks();
	testConversation();
	testCameraAttachments();
	testCameraChannels();
	testCameraCommands();
	testMissionSceneCommands();
	testMissionSlotOwnership();
	testDeferredSequence();
	testSpecialProfilesAndStages();
	testReportedEventsAndSpeech();
	testMissionBankEvents();
	testZeroCamera();
	testNpcMovementCommands();
	testRoadRoutes();
	testVehiclePhysicsCommands();
	testCreditsAndWorldPresentation();
	testParticleCommands();
	testPropPhysicsCommands();
	testObjectMotion();
	testPropMotion();
	testPropCollisions();
	testObjectDamage();
	testReleaseAndCollision();
	testThreadRoutesAndWarp();
	testScriptObjects();
	testWorldCommands();
	testSpatialCommands();
	testSwitchContinuation();
	testMissionCommands();
	testAnimationTasks();
	testEventPriority();
	testEventRules();
	testScriptEffects();
	testSequences();
	testFacingSequence();
	testNestedSequences();
	testSprites();
	testRecordings();
	testContacts();
	testAreaCommands();
	testEntryCommands();
	testGangLifecycle();
	testGroupOrders();
	testGroups();
	testIntroCommands();
	testTraffic();
	testLoadedCarSelection();
	testStreamingRequests();
	testModelQueries();
	testVehicleModelTypes();
	testParkedCarRules();
	testVehicleSearchCommands();
	testCarGenerators();
	testPlatesAndTrains();
	testCharProofs();
	testTrafficAndProofs();
	testScriptRules();
	testTextCommands();
	testDriver();
	testVehicleDamagePolicy();
	testDamageCauses();
	testNpcStatsAndPause();
	testDamageEntities();
	testStuckCars();
	testCarEscorts();
	testRoadCommands();
	testCarAccess();
	testCarParts();
	testGarages();
	testRestarts();
	testPoliceRules();
	testCollisionLoading();
	testMinigameAndVehicles();
	testPlayerControls();
	testActorMounts();
	testRecoveryTasks();
	testActorActions();
	testLookTasks();
	testPairedSocial();
	testSocialTasks();
	testDrivingPolicy();
	testVehicleMissionTypes();
	testPursuitSteering();
	testDriveModes();
	testTrafficTasks();
	testSeatCommands();
	testPassenger();
	testMissionLocals();
	testVerticalMission();
	testFaultIsolation();
	testBackgroundStreams();
	testRealMainScm();
	testRyderStartup(false, false, false);
	testRyderStartup(true, false, false);
	testRyderStartup(false, true, false);
	testRyderStartup(false, false, true);
	printf("All SCM VM tests passed!\n");
	return 0;
}
