#pragma once

#include <stdint.h>
#include <string.h>

#include "game/scm_text.h"

namespace scm {

// CTheScripts::IntroRectangles. Textures are one-based in SCM. Zero is
// reserved here for an untextured rectangle, never a sprite slot.
struct SpriteCommands {
	// VIDPOK uses slot 65 for LD_POKE/BACKCYAN.
	static constexpr int Slots = 65, Capacity = 64;
	struct Binding {
		char dictionary[17], name[17];
		bool changed, preload;
	};
	struct Draw {
		float x, y, width, height, angle;
		TextColour colour;
		uint8_t slot;
		bool beforeFade;
		uint8_t attempts;
		bool pending;
	};
	char current[17]{};
	Binding bindings[Slots]{};
	Draw draws[Capacity]{};
	uint8_t count = 0, carried = 0;
	bool dirty = false;
	bool beforeFade = false;

	// A single-tick draw may have to wait for a VBlank upload. Reuse
	// the same queue, giving new poses priority over stale coordinates.
	void begin() {
		carried = 0;
		for (int i = 0; i < count; ++i) {
			auto d = draws[i];
			if (!d.pending || d.attempts >= 8) continue;
			d.pending = false;
			++d.attempts;
			draws[carried++] = d;
		}
		count = carried;
		beforeFade = false;
	}
	void cancelPending(int slot) {
		int out = 0;
		for (int i = 0; i < carried; ++i)
			if (draws[i].slot != slot) draws[out++] = draws[i];
		if (out == carried) return;
		memmove(draws + out, draws + carried, (count - carried) * sizeof(Draw));
		count -= carried - out;
		carried = out;
	}
	void clear() {
		count = carried = 0;
		beforeFade = false;
		dirty = true;
		current[0] = 0;
		for (auto& b : bindings) {
			b.dictionary[0] = b.name[0] = 0;
			b.changed = true;
			b.preload = false;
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
		char key[17]{};
		for (int i = 0; name[i]; ++i)
			key[i] = name[i] >= 'a' && name[i] <= 'z' ? name[i] - ('a' - 'A') : name[i];
		if (!strcmp(b.dictionary, current) && !strcmp(b.name, key)) return;
		if (carried) cancelPending(slot);
		memcpy(b.dictionary, current, sizeof current);
		memcpy(b.name, key, sizeof key);
		b.preload = key[0] != 0;
		dirty = b.changed = true;
	}
	void push(int slot, float x, float y, float w, float h, TextColour colour, float angle=0) {
		const bool before = beforeFade;
		beforeFade = false;
		if (slot < 0 || slot > Slots || (slot && !bindings[slot-1].name[0]) ||
		    !colour.a || !w || !h || !(angle>=-360000 && angle<=360000)) return;
		if (carried && slot) cancelPending(slot);
		if (count == Capacity && carried) cancelPending(draws[0].slot);
		if (count < Capacity) draws[count++] = {x, y, w, h, angle, colour, (uint8_t)slot, before, 0, false};
	}
};

}
