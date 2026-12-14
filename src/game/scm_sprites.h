#pragma once

#include <stdint.h>
#include <string.h>

#include "game/scm_text.h"

namespace scm {

// CTheScripts::IntroRectangles. Textures are one-based in SCM. Zero is
// reserved here for an untextured rectangle, never a sprite slot.
struct SpriteCommands {
	static constexpr int Slots = 64, Capacity = 64;
	struct Binding {
		char dictionary[17], name[17];
		bool changed;
	};
	struct Draw {
		float x, y, width, height, angle;
		TextColour colour;
		uint8_t slot;
		bool beforeFade;
	};
	char current[17]{};
	Binding bindings[Slots]{};
	Draw draws[Capacity]{};
	uint8_t count = 0;
	bool beforeFade = false;

	void begin() { count = 0; beforeFade = false; }
	void clear() {
		begin();
		current[0] = 0;
		for (auto& b : bindings) {
			b.dictionary[0] = b.name[0] = 0;
			b.changed = true;
		}
	}
	void dictionary(const char* name) {
		current[0] = 0;
		for (int i = 0; name[i]; ++i) {
			char c = name[i];
			if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
			if (i >= 16 || !((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_')) {
				current[0] = 0;
				return;
			}
			current[i] = c;
			current[i + 1] = 0;
		}
	}
	void bind(int slot, const char* name) {
		if (slot < 1 || slot > Slots) return;
		auto& b = bindings[slot - 1];
		if (strlen(name) > 16 || !current[0]) name = "";
		if (!strcmp(b.dictionary, current) && !strcmp(b.name, name)) return;
		memcpy(b.dictionary, current, sizeof current);
		strcpy(b.name, name);
		b.changed = true;
	}
	void push(int slot, float x, float y, float w, float h, TextColour colour, float angle=0) {
		const bool before = beforeFade;
		beforeFade = false;
		if (count == Capacity || slot < 0 || slot > Slots || (slot && !bindings[slot-1].name[0]) ||
		    !colour.a || !w || !h || !(angle>=-360000 && angle<=360000)) return;
		draws[count++] = {x, y, w, h, angle, colour, (uint8_t)slot, before};
	}
};

}
