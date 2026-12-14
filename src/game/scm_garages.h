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

	void reset() {
		freeSprays = noSprays = false;
		serviced = -1;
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
	int quote(int id, int handle, const float* pos, int cash) {
		for (int i = 0; i < 3; ++i)
			if (!(pos[i] > -4096.f && pos[i] < 4096.f)) return -1;
		const int x = (int)(pos[0]*8.f), y = (int)(pos[1]*8.f), z = (int)(pos[2]*8.f);
		for (int i = 0; i < count; ++i) {
			const auto& g = entries[i];
			if (g.type != Garage::Respray || !g.contains(x, y, z)) continue;
			if (serviced == id || !g.open(noSprays) || (g.target && g.target != handle)) return -1;
			const int fee = freeSprays || g.free ? 0 : 100;
			if (cash < fee) return -1;
			serviced = id;
			return fee;
		}
		serviced = -1;
		return -1;
	}
};

}
