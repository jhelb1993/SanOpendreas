#pragma once

#include <stdint.h>

namespace scm {

// CTheScripts::IntroTextLines. Store keys instead of pointers into replaceable
// mission GXT tables. Each DISPLAY_TEXT captures the current CFont state.
struct TextColour {
	uint8_t r, g, b, a;
};
struct TextStyle {
	float width = 1.f, height = 1.f, wrap = 640.f, centreSize = 640.f;
	TextColour colour{255, 255, 255, 255}, drop{0, 0, 0, 255};
	uint8_t font = 1, shadow = 0, edge = 0;
	bool centre = false, right = false, justify = false, proportional = true;
	bool background = false, beforeFade = false;

	// Cap a single 32x20 glyph at the 640x480 virtual canvas.
	void setScale(float x, float y) {
		width = !(x > 0) ? 0 : x > 20 ? 20 : x;
		height = !(y > 0) ? 0 : y > 24 ? 24 : y;
	}
};
struct TextDraw {
	TextStyle style;
	float x, y;
	char key[17];
	int32_t numbers[2];
	uint8_t count;
	void format(const char* source, char* out, unsigned capacity) const;
};
struct HudVisibility {
	// CHud::m_ItemToFlash, in Sanny Builder HudObject order.
	enum Item { None=-1, Weapon, Clock, Score, Armour, Health, Wanted, Zone, Car, Radar, Blip, Breath };
	char areaKey[9]{};
	uint16_t areaMs=0;
	int8_t flashing=None;
	uint16_t flashMs=0;
	bool crosshair=false, subtitlesBeforeFade=false, distantMarkers=false;
	void flash(int id) {
		flashing=id>=Weapon && id<=Breath ? id : int(None);
		flashMs=flashing==None ? 0 : 2000;
	}
	int hidden() const { return flashMs && ((flashMs-1)/250)%2 ? int(flashing) : int(None); }
	void resetEffects() { areaMs=0; flash(None); crosshair=subtitlesBeforeFade=distantMarkers=false; }
	bool hud = true, radar = true, zones = true, cars = true;
};
struct TextWindow {
	float x1,y1,x2,y2;
	char key[17];
	int layer;
};

struct TextCommands {
	static constexpr int MAX_LINES = 16;
	TextStyle style;
	TextDraw lines[MAX_LINES];
	TextWindow windows[4];
	uint8_t count = 0, windowCount = 0;
	void window(const TextWindow& w) {
		if (windowCount == 4) return;
		int i = windowCount++;
		while (i && windows[i-1].layer > w.layer) {
			windows[i] = windows[i-1];
			--i;
		}
		windows[i] = w;
	}
	bool enabled = false;
};

}
