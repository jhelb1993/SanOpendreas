#pragma once

#include "game/world_area.h"

#include <stdint.h>
#include <string.h>
#include "game/scm_text.h"

namespace scm {

// CHudColours::GetRGB. Preserve 8-bit channels until the final DS draw.
inline TextColour hudColour(int id) {
	static constexpr TextColour colours[] = {
		{180,25,29,255}, {54,104,44,255}, {50,60,127,255}, {172,203,241,255},
		{225,225,225,255}, {0,0,0,255}, {144,98,16,255}, {168,110,252,255},
		{150,150,150,255}, {104,15,17,255}, {38,71,31,255}, {226,192,99,255},
		{74,90,107,255}, {20,25,200,255}, {255,255,0,255}
	};
	return (unsigned)id < sizeof colours / sizeof *colours ? colours[id] : TextColour{};
}

// C3dMarkers user markers have a separate lifetime from radar blips.
struct UserMarkers {
	struct Slot { float x,y,z; int handle,area,colour; };
	Slot slots[8]{};
	uint32_t serial=0;
	void clear() { for (auto& s:slots) s.handle=0; }
	int add(float x,float y,float z,int colour,int area) {
		if (!(x>=-16000 && x<=16000 && y>=-16000 && y<=16000 && z>=-16000 && z<=16000)) return 0;
		for (auto& s:slots) if (!s.handle) {
			serial=serial>=0x7fffffff ? 1 : serial+1;
			s={x,y,z,int(serial),area,colour};
			return s.handle;
		}
		return 0;
	}
	void remove(int h) { for (auto& s:slots) if (s.handle==h) s.handle=0; }
};

// CRadar script markers are independent of the mission route and HUD sprites.
struct ScriptRadar {
	enum Target : uint8_t { Free, Coord, Car, Char, Object, Pickup, Contact, Searchlight };
	struct Marker {
		float x, y, z;
		Target target;
		uint16_t handle;
		uint16_t radius;
		uint8_t display, appearance;
		// CRadar::ChangeBlipScale. Fit the outlined square inside the DS disc.
		int drawRadius(bool frontend = false) const {
			return frontend ? 1 : radius > 34 ? 34 : radius;
		}
		bool friendly, always, shortRange;
		int16_t entry;
		int16_t area;
		// Keep the SCM colour key so 07E0 can toggle a threat without
		// overwriting an explicit palette index or packed RGBA.
		uint32_t colour;
		TextColour tint() const {
			// CRadar::GetRadarTraceColour (bright script markers).
			if (appearance == 1) return hudColour(2);
			if (appearance == 2) return hudColour(0);
			if (colour == 7) return hudColour(friendly ? 2 : 0);
			static constexpr uint8_t palette[] = {0, 1, 3, 4, 11, 0, 3, 0, 11};
			if (colour < sizeof palette) return hudColour(palette[colour]);
			return {uint8_t(colour >> 24), uint8_t(colour >> 16), uint8_t(colour >> 8), uint8_t(colour)};
		}
	};
	static constexpr int Capacity = 64;
	Marker slots[Capacity]{};
	uint32_t version = 0;
	int zoom = 0, area = 0;
	bool hideFrontend = false, allLevels = false, onMission = false;

	Marker* get(int h) {
		return h > 0 && h <= Capacity && slots[h-1].target != Free ? &slots[h-1] : nullptr;
	}
	bool worldMarker(const Marker& m, int level) const {
		return m.target != Free && !(onMission && m.target == Contact) &&
		       (m.display & 1) && world::visibleInArea(m.area, level);
	}
	bool visible(const Marker& m) const {
		return m.target != Free && !(onMission && m.target == Contact) && (m.display & 2) && (allLevels || world::visibleInArea(m.area, area));
	}
	int add(Target target, int handle, float x, float y, float z, int level) {
		for (int i = 0; i < Capacity; ++i) {
			auto& m = slots[i];
			if (m.target != Free) continue;
			const uint32_t colour = target == Car || target == Char ? 7u :
			                        target == Object || target == Pickup ? 1u : 8u;
			m = {x,y,z,target,(uint16_t)handle,1,2,0,false,false,false,-1,(int16_t)level,colour};
			++version;
			return i + 1;
		}
		return 0;
	}
	void remove(int h) {
		if (auto* m = get(h)) { m->target = Free; ++version; }
	}
	void detach(Target target, int handle) {
		for (auto& m : slots) if (m.target == target && m.handle == handle) {
			// A retained tracking blip must not bind to the next entity in this slot.
			m.target = m.always ? Coord : Free;
			m.handle = 0;
			++version;
		}
	}
	void reset(bool keepContacts = false) {
		const uint32_t next = version + 1;
		for (auto& m : slots) if (!keepContacts || m.target != Contact) m.target = Free;
		zoom = area = 0;
		onMission = hideFrontend = allLevels = false;
		version = next;
	}
	void setFriendly(int h, bool on) {
		if (auto* m = get(h); m && m->friendly != on) {
			m->friendly = on;
			++version;
		}
	}
	void setColour(int h, uint32_t colour) {
		if (auto* m = get(h); m && m->colour != colour) {
			m->colour = colour;
			++version;
		}
	}
	void scale(int h, int size) {
		if (auto* m = get(h)) {
			const uint16_t radius = size < 0 ? 0 : size > 65535 ? 65535 : size;
			if (m->radius != radius) { m->radius = radius; ++version; }
		}
	}
	void display(int h, int mode) {
		auto* m = get(h);
		if (m && (unsigned)mode <= 3 && m->display != mode) { m->display = mode; ++version; }
	}
	void appearance(int h, int value) {
		auto* m = get(h);
		if (m && m->target == Coord && (unsigned)value <= 2 && m->appearance != value) {
			m->appearance = value;
			++version;
		}
	}
};

// COnscreenTimer entries bind the variable, not a copy of its value.
// SCM global addresses can be unaligned. The VM unbinds local addresses
// before releasing or recycling a thread's local bank.
struct HudValue {
	void* ref = nullptr;
	char key[17]{};
	bool alternate = false; // count up for clocks, percentage bar for counters
	uint32_t flashMs = 0;

	int32_t value() const {
		int32_t n = 0;
		if (ref) memcpy(&n, ref, sizeof n);
		return n;
	}
};

struct HudMessage {
	char key[17]{};
	int32_t numbers[6]{};
	char replacement[17]{};
	bool remember = false;
	void format(const char* source,const char* insert,char* out,unsigned size) const;
	int style = 0;
	uint8_t count = 0;
	uint32_t remaining = 0;

	bool active() const { return key[0] != 0; }
	void set(const char* label, int ms, int kind, int n = 0, int first = 0, int second = 0) {
		*this = {};
		unsigned i = 0;
		for (; i + 1 < sizeof key && label[i]; ++i) key[i] = label[i];
		key[i] = 0;
		style = kind;
		count = n;
		numbers[0] = first;
		numbers[1] = second;
		remaining = ms > 0 ? (uint32_t)ms : 0;
	}
	void tick(uint32_t ms) {
		if (!remaining) return;
		remaining = ms < remaining ? remaining-ms : 0;
		if (!remaining) key[0] = 0;
	}
};

struct MessageQueue {
	HudMessage pending[3]{};
	uint8_t count = 0;
	void push(const HudMessage& msg) {
		if (count < 3) pending[count++]=msg;
	}
	void remove(int index) {
		--count;
		for (int i=index; i<count; ++i) pending[i]=pending[i+1];
	}
};

struct MissionHud {
	MessageQueue subtitles{}, titles{};
	bool rememberNext = true;
	bool customPosition = false, titleBeforeFade = false;
	int margin = 0, messageWidth = 0, helpWidth = 0;
	HudValue timer{}, counters[4]{};
	HudMessage small{}, big{}, help{};
	bool frozen = false, showStats = true, force = false, timerBars = false;
	int beepSeconds = 0;
	int statId = 0;
	float change = 0;
	uint32_t statMs = 0;

	// INTRO1 prints the result immediately before MISSION_HAS_FINISHED.
	// Drop timers and queued mission prompts, but let the result expire normally.
	void finishMission() {
		const HudMessage result=big;
		const bool reward=statId==224 && statMs;
		const float delta=change;
		const uint32_t remaining=statMs;
		*this={};
		if (!strncmp(result.key,"M_PASS",6) || !strncmp(result.key,"M_FAIL",6)) big=result;
		if (reward) { statId=224; change=delta; statMs=remaining; }
	}
	void release(void* bank, size_t bytes) {
		auto unbind = [&](HudValue& v) {
			if (v.ref && (uintptr_t)v.ref - (uintptr_t)bank < bytes) v = {};
		};
		unbind(timer);
		for (auto& c : counters) unbind(c);
	}
	void stat(int id, float delta) {
		if (!showStats || !delta || id < 0) return;
		statId = id;
		change = delta;
		statMs = 3000;
	}
	bool tick(uint32_t ms) {
		help.tick(ms);
		statMs = ms < statMs ? statMs-ms : 0;
		for (auto& c : counters) c.flashMs = ms < c.flashMs ? c.flashMs-ms : 0;
		if (!timer.ref || frozen || !ms) return false;
		const int32_t before = timer.value();
		const int64_t next = (int64_t)before + (timer.alternate ? (int64_t)ms : -(int64_t)ms);
		const int32_t after = next < 0 ? 0 : next > INT32_MAX ? INT32_MAX : (int32_t)next;
		memcpy(timer.ref, &after, sizeof after);
		if (!timer.alternate && !after) timer = {};
		return beepSeconds > 0 && after > 0 && after / 1000 < before / 1000 && after / 1000 < beepSeconds;
	}
};

} // namespace scm
