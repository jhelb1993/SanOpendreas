#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace scm {

// CGarage. Store the two IPL basis vectors and height interval in eighths
// of a metre. The four XY corners need not be aligned with the map axes.
struct Garage {
	static constexpr uint8_t Respray = 5;
	enum Door : uint8_t { Auto, Open, Closed };
	char name[9];
	int16_t x, y, bottom, top, ax, ay, bx, by;
	uint8_t originalType, type;
	Door door;
	bool inactive, free;
	int16_t target;

	static char upper(char c) { return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c; }
	bool named(const char* label) const {
		if (!*label) return false;
		for (int i = 0; i < 9; i++) {
			if (upper(label[i]) != name[i]) return false;
			if (!name[i]) return true;
		}
		return false;
	}
	void reset() {
		type = originalType;
		door = Auto;
		inactive = free = false;
		target = 0;
	}
	bool contains(int px, int py, int pz) const {
		if (pz < bottom || pz > top) return false;
		const int dx = px - x, dy = py - y;
		const int det = ax * by - ay * bx;
		const int u = dx * by - dy * bx, v = dy * ax - dx * ay;
		return det > 0 ? u >= 0 && v >= 0 && u <= det && v <= det
		               : det < 0 && u <= 0 && v <= 0 && u >= det && v >= det;
	}
	// Centre in eighths of a metre, including rotated garages.
	int centerX() const { return x + (ax + bx) / 2; }
	int centerY() const { return y + (ay + by) / 2; }
	bool near(int px, int py, int radius) const {
		const int dx = px - centerX(), dy = py - centerY();
		return dx >= -radius && dx <= radius && dy >= -radius && dy <= radius &&
		       dx * dx + dy * dy <= radius * radius;
	}
	bool open(bool noSprays) const {
		if (inactive || (type == Respray && noSprays)) return false;
		return door == Open || (door == Auto && type == Respray);
	}
};

struct Garages {
	static constexpr int Capacity = 56;
	Garage entries[Capacity]{};
	int count = 0;
	bool freeSprays = false, noSprays = false;
	int serviced = -1; // vehicle pool index, until the car leaves the bay

	enum Result { Unavailable = -1, Poor = -2, Stop = -3, Rejected = -4, Clean = -5 };
	int lastResult = Unavailable;
	int visit = -1;
	uint64_t doors = 0;
	static_assert(Capacity <= 64);
	// CGarage::Update. Only toggle geometry when the proximity mask changes.
	bool updateDoors(int px, int py) {
		uint64_t next = 0;
		for (int i = 0; i < count; ++i) {
			const auto& g = entries[i];
			if (g.originalType != Garage::Respray || !g.open(noSprays)) continue;
			if (g.door == Garage::Open || g.near(px, py, 24 * 8)) next |= uint64_t(1) << i;
		}
		if (doors == next) return false;
		doors = next;
		return true;
	}
	bool openDoorAt(int x, int y, int z) const {
		for (uint64_t bits = doors; bits; bits &= bits - 1) {
			const auto& g = entries[__builtin_ctzll(bits)];
			if (z >= g.bottom - 8 && z <= g.top + 8 && g.near(x, y, 10 * 8)) return true;
		}
		return false;
	}
	void leave() {
		visit = serviced = -1;
		lastResult = Unavailable;
	}
	void reset() {
		freeSprays = noSprays = false;
		leave();
		for (int i = 0; i < count; i++) entries[i].reset();
	}
	void release(int handle) {
		if (handle <= 0) return;
		for (int i = 0; i < count; i++)
			if (entries[i].target == handle) entries[i].target = 0;
	}
	// Coordinates in stock IPLs are textual. Only parse the small grge section.
	void parse(char* text) {
		bool active = false;
		for (char* line = text; line && count < Capacity;) {
			char* next = strchr(line, '\n');
			if (next) *next++ = 0;
			while (*line == ' ' || *line == '\t') ++line;
			if (!strncmp(line, "grge", 4)) active = true;
			else if (active && !strncmp(line, "end", 3)) return;
			else if (active) {
				float p[8];
				int flags, type;
				Garage g{};
				const int n = sscanf(line, "%f, %f, %f, %f, %f, %f, %f, %f, %d, %d, %8[^, \t\r\n]",
				                     p, p+1, p+2, p+3, p+4, p+5, p+6, p+7, &flags, &type, g.name);
				if (n >= 10 && type > 0 && type <= 255) {
					int q[8];
					bool valid = true;
					for (int j = 0; j < 8; ++j) {
						if (!(p[j] > -4095.f && p[j] < 4095.f)) { valid = false; break; }
						q[j] = (int)(p[j] * 8.f + (p[j] < 0 ? -.5f : .5f));
					}
					// Reject oversized edges before narrowing to s16 or multiplying.
					for (int j = 3; valid && j <= 6; ++j) {
						const int delta = q[j] - q[(j - 3) % 2];
						if (delta < -2048 || delta > 2048) valid = false;
					}
					if (valid && q[2] < q[7]) {
						for (char& ch : g.name) ch = Garage::upper(ch);
						g.x = q[0]; g.y = q[1]; g.bottom = q[2]; g.top = q[7];
						g.ax = q[3] - g.x; g.ay = q[4] - g.y;
						g.bx = q[5] - g.x; g.by = q[6] - g.y;
						g.type = g.originalType = (uint8_t)type;
						entries[count++] = g;
					}
				}
			}
			line = next;
		}
	}
	// A negative quote means the service cannot start. Charge only once per visit.
	int quote(int id, int handle, const float* pos, int cash,
	          bool eligible = true, bool needed = true, bool stopped = true) {
		for (int i = 0; i < 3; ++i)
			if (!(pos[i] > -4096.f && pos[i] < 4096.f)) { leave(); return Unavailable; }
		const int x = (int)(pos[0]*8.f), y = (int)(pos[1]*8.f), z = (int)(pos[2]*8.f);
		for (int i = 0; i < count; ++i) {
			const auto& g = entries[i];
			if (g.type != Garage::Respray || !g.contains(x, y, z)) continue;
			if (visit != i) { leave(); visit = i; }
			if (serviced == id || !g.open(noSprays) || (g.target && g.target != handle)) return Unavailable;
			if (!eligible) return Rejected;
			if (!needed) return Clean;
			if (!stopped) return Stop;
			const int fee = freeSprays || g.free ? 0 : 100;
			if (cash < fee) return Poor;
			serviced = id;
			return fee;
		}
		leave();
		return Unavailable;
	}
};

}
