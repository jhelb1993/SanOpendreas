// g++ -Wno-unused-result -O2 -std=c++17 -ffunction-sections -fdata-sections -Wl,--gc-sections -Itools/hosthud -I. -Isrc -Iplatform/nds tools/tests/hud_names_test.cpp tools/hosthud/shim.cpp platform/nds/game/hud/{hudfont,hudtex,subfb}.cpp platform/nds/assets/txdfile.cpp platform/nds/mem/mem.cpp src/mem/tlsf.cpp -o /tmp/hud-names-test
// Run in a directory where game: points to the converted assets.
#include "game/hud/chud.cpp"
#include "game/hud/radar.cpp"
#include <cassert>
namespace player { State g{}; }
// Exercise the exterior radar without script markers or interior transitions.
namespace world { int area() { return 0; } }
namespace entryexits { bool entranceOnLevel(int, int, float&, float&) { return false; } }
namespace scm_host { const scm::WorldRules& rules() { static const scm::WorldRules value{}; return value; } }
#include <initializer_list>

using namespace chud;

// A rotating marker over a changing background exposes erased or double-blended pixels.
static void map(int angle) {
	subfb::rect(0, 76, RADAR_BOX_X1, 116, subfb::rgb(20, 30 + angle % 200, 90));
	player::g.heading = angle * (3.14159265f / 32768.f);
	radar::drawBlips();
}

int main() {
	subfb::init();
	assert(hudfont::init());
	static const u16 marker[] = {0xffff,0xffff,0xffff,0xffff,0x83ff,0xffff,0xffff,0xffff,0xffff};
	static const u8 alpha[] = {255,255,255,255,255,255,255,255,255};
	auto& blip = radar::s_blips[0];
	blip.on = true;
	blip.x = 600;
	blip.spr = {3, 3, marker, alpha};
	radar::s_range = 300;
	const int offsets[][2] = {{50,0}, {0,50}, {-50,0}, {0,-50}};
	for (int i = 0; i < 4; ++i) {
		map(i * 16384);
		const int x = radar::CX + offsets[i][0], y = radar::CY + offsets[i][1];
		assert(subfb::frame()[y * subfb::W + x] == marker[4]);
	}
	// Invalidate the synthetic map used by the cardinal-direction checks.
	subfb::clear(0);
	c_bg = rgb(80,112,176);
	c_green = rgb(54,104,44);
	c_lightBlue = rgb(172,203,241);
	c_black = rgb(0,0,0);
	static u16 incremental[subfb::W * subfb::H];
	int angle = 0, frames = 0;
	for (const char* name : {"Ganton", "Los Santos International Airport"}) {
		s_zoneShow = (const GxtChar*)name;
		s_vehShow = (const GxtChar*)"Greenwood";
		for (int i = 0; i < 640; ++i) {
			s_zoneAlpha = i < 256 ? i : i < 384 ? 255 : 639 - i;
			s_vehAlpha = i > 200 && i < 440 ? 128 : 0;
			const bool move = i % 4 == 0;
			if (move) angle += 203;
			const Repaint repaint = planRepaint(angle);
			if (i == 100) assert(namesOverlapRadar() == (name[0] == 'L'));
			if (i == 101) assert(repaint.radar == namesOverlapRadar());
			if (i == 301) assert(!repaint.radar && !repaint.names);
			if (repaint.radar) map(angle);
			if (repaint.names) {
				subfb::rect(120, 148, 136, 44, c_bg);
				drawNames();
			}
			memcpy(incremental, subfb::frame(), sizeof incremental);
			map(angle);
			subfb::rect(120, 148, 136, 44, c_bg);
			if (s_zoneAlpha)
				hudfont::print(hudfont::STYLE_GOTHIC, RCOL, ZONE_Y, s_zoneShow,
				               0.55f, 0.9f, c_lightBlue, hudfont::RIGHT, 2, c_black, s_zoneAlpha);
			if (s_vehAlpha)
				hudfont::print(hudfont::STYLE_MENU, RCOL, VEHICLE_Y, s_vehShow,
				               0.5f, 0.75f, c_green, hudfont::RIGHT, 2, c_black, s_vehAlpha);
			assert(!memcmp(incremental, subfb::frame(), sizeof incremental));
			++frames;
		}
	}
	printf("%d label frames match full redraws\n", frames);
}
