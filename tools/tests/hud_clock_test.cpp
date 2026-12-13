// g++ -Wno-unused-result -O2 -std=c++17 -ffunction-sections -fdata-sections -Wl,--gc-sections -Itools/hosthud -I. -Isrc -Iplatform/nds tools/tests/hud_clock_test.cpp tools/hosthud/shim.cpp platform/nds/game/hud/{hudfont,hudtex,subfb}.cpp platform/nds/assets/txdfile.cpp platform/nds/mem/mem.cpp src/mem/tlsf.cpp -o /tmp/hud-clock-test
// Run in a directory where game: points to the converted assets.
#include "game/hud/chud.cpp"
#include <cassert>
namespace player { State g{}; unsigned g_clockH, g_clockM; }

int main() {
	using namespace chud;
	subfb::init();
	assert(hudfont::init());
	c_bg = rgb(80,112,176);
	c_lightGray = rgb(225,225,225);
	c_green = rgb(54,104,44);
	c_black = rgb(0,0,0);
	c_red = rgb(180,25,29);
	c_gold = rgb(144,98,16);
	c_darkGray = rgb(150,150,150);
	c_lightBlue = rgb(172,203,241);
	auto& p = player::g;
	p.maxHealth = p.maxArmour = p.maxBreath = p.breath = p.health = 100;
	p.money = 350;
	subfb::clear(c_bg);
	static u16 incremental[subfb::W * subfb::H];
	for (int i = 0; i < 1500; ++i) {
		player::g_clockH = i / 60 % 24;
		player::g_clockM = i % 60;
		if (i >= 1440) {
			p.money = i % 2 ? -100 : 12345678;
			p.health = i % 100;
			p.armour = i % 3 ? 70 : 0;
			p.breath = i % 4 ? 50 : 100;
			p.wantedLevel = i % 7;
		}
		s_missionBox.valid = true;
		drawStats();
		if (i && i < 1440) assert(s_missionBox.valid);
		memcpy(incremental, subfb::frame(), sizeof incremental);
		subfb::clear(c_bg);
		drawClock();
		drawMoney();
		drawWanted(drawBars());
		assert(!memcmp(incremental, subfb::frame(), sizeof incremental));
	}
	puts("1500 incremental HUD updates match full redraws");
}
