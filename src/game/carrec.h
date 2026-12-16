#pragma once

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace carrec {

// CVehicleRecording. Original VER2 carrec.img sectors contain little-endian
// 32-byte frames followed by padding. The first timestamp is zero.
struct Frame {
	uint32_t ms;
	int16_t velocity[3];
	int8_t right[3], forward[3], steering;
	uint8_t gas, brake, handbrake;
	float pos[3];
};
static_assert(sizeof(Frame) == 32);

struct Clip {
	Frame* frames;
	uint32_t offset;
	uint16_t id, bytes, read, count, searched;
	uint8_t users, retry;
	bool released;
};

// Only the requested paths occupy STREAM. Service one IMG sector per tick,
// including directory lookup. A removal defers freeing active playback data.
struct Bank {
	static constexpr unsigned Budget = 96 * 1024;
	Clip clips[16]{};
	unsigned next = 0;
	FILE* file = nullptr;
	uint32_t cursor = 0, entries = 0, allocated = 0;

	Clip* find(int id) {
		if (id > 0) for (auto& c : clips) if (c.id == id) return &c;
		return nullptr;
	}
	bool loaded(int id) {
		const auto* c = find(id);
		return c && c->count && !c->released;
	}
	void request(int id) {
		if (id <= 0 || id > 999) return;
		if (auto* c = find(id)) { c->released = false; return; }
		for (auto& c : clips) if (!c.id) {
			c.id = id;
			return;
		}
	}
	template<class Host> void discard(Host& host, Clip& c) {
		if (c.frames) { host.freeBytes(c.frames); allocated -= c.bytes; }
		c = {};
	}
	template<class Host> void remove(Host& host, int id) {
		if (auto* c = find(id)) {
			if (c->users) c->released = true;
			else discard(host, *c);
		}
	}
	template<class Host> void reset(Host& host) {
		for (auto& c : clips) discard(host, c);
		if (file) fclose(file);
		file = nullptr;
		cursor = entries = next = 0;
	}

	template<class Host> void service(Host& host, const char* path) {
		Clip* pending = nullptr;
		// Keep scanning from the current directory page as new requests arrive.
		// A clip waiting for free STREAM space must not block smaller clips.
		for (auto& c : clips) if (c.released && !c.users) discard(host, c);
		constexpr unsigned slots = sizeof clips / sizeof *clips;
		for (unsigned i = 0; i < slots; ++i) {
			auto& c = clips[(next + i) % slots];
			if (c.retry) { --c.retry; continue; }
			if (!c.id || c.count || (!c.frames && allocated + c.bytes > Budget)) continue;
			if (!pending || c.frames || (!pending->offset && c.offset)) pending = &c;
			if (c.frames) break;
		}
		if (!pending) {
			if (file) { fclose(file); file = nullptr; }
			return;
		}
		if (!file) {
			file = fopen(path, "rb");
			uint32_t header[2];
			if (!file || fread(header, 8, 1, file) != 1 || memcmp(header, "VER2", 4) ||
			    !header[1] || header[1] > 4096) {
				if (file) fclose(file);
				file = nullptr;
				for (auto& c : clips) if (!c.count) discard(host, c);
				return;
			}
			entries = header[1];
			cursor = 0;
			for (auto& slot : clips) slot.searched = 0;
		}
		auto& c = *pending;
		if (!c.offset) {
			struct Row { uint32_t sector; uint16_t size, reserved; char name[24]; };
			Row rows[16];
			const unsigned n = entries - cursor < 16 ? entries - cursor : 16;
			if (fseek(file, 8 + cursor * sizeof(Row), SEEK_SET) || fread(rows, sizeof(Row), n, file) != n) {
				for (auto& slot : clips) if (!slot.offset) discard(host, slot);
				return;
			} else {
				cursor += n;
				for (unsigned i = 0; i < n; ++i) {
					const auto& row = rows[i];
					const char* s = row.name;
					if (memcmp(s, "carrec", 6) || memcmp(s + 9, ".rrr", 5) ||
					    unsigned(s[6]-'0') > 9 || unsigned(s[7]-'0') > 9 || unsigned(s[8]-'0') > 9 ||
					    !row.size || row.size > 16 || !row.sector || row.sector > 0xffff) continue;
					auto* match = find((s[6]-'0')*100 + (s[7]-'0')*10 + s[8]-'0');
					if (match && !match->offset) {
						match->offset = row.sector * 2048;
						match->bytes = row.size * 2048;
					}
				}
			}
			if (cursor == entries) cursor = 0;
			for (auto& slot : clips)
				if (slot.id && !slot.offset && (slot.searched += n) >= entries) discard(host, slot);
			return;
		}
		if (!c.frames) {
			next = (&c - clips + 1) % slots;
			c.frames = (Frame*)host.allocBytes(c.bytes);
			if (!c.frames) { c.retry = 15; return; }
			allocated += c.bytes;
		}
		if (fseek(file, c.offset + c.read, SEEK_SET) ||
		    fread((uint8_t*)c.frames + c.read, 2048, 1, file) != 1) {
			discard(host, c);
			return;
		}
		const int first = c.read / sizeof(Frame);
		c.read += 2048;
		const int end = c.read / sizeof(Frame);
		for (int i = first; i < end; ++i) {
			const Frame& f = c.frames[i];
			if (i && !f.ms) { c.count = i; break; }
			if ((!i && f.ms) || (i && f.ms <= c.frames[i-1].ms) || f.ms > 3600000 ||
			    !(fabsf(f.pos[0]) < 32768 && fabsf(f.pos[1]) < 32768 && fabsf(f.pos[2]) < 32768)) {
				discard(host, c);
				return;
			}
		}
		if (!c.count && c.read == c.bytes) c.count = end;
		if (c.count == 1) discard(host, c);
	}
};

struct Track {
	Clip* clip;
	float time, speed;
	int index;
	uint16_t pending;
	bool paused, loop, ai;

	void stop() {
		if (clip) --clip->users;
		*this = {};
	}
	void start(Clip& c, bool repeat, bool drive) {
		stop();
		pending = c.id;
		speed = 1;
		loop = repeat;
		ai = drive;
		attach(&c);
	}
	// A pending start holds only the ID, never a pointer into a reusable slot.
	bool attach(Clip* c) {
		if (!pending) return false;
		if (!c || c->id != pending || c->released) { stop(); return false; }
		if (!c->count) return false;
		pending = 0;
		clip = c;
		++c->users;
		return true;
	}
	// CVehicleRecording::RestoreInfoForCar. Steering and reverse throttle
	// use signed bytes in the PC archive. Pedal states are held per frame.
	template<class Vehicle> void controls(Vehicle& v) const {
		const auto& f = clip->frames[time >= duration() ? clip->count - 1 : index];
		const bool hold = paused || !speed || v.held();
		v.steer = hold ? 0.f : f.steering * .05f;
		v.gas = hold ? 0.f : int8_t(f.gas) * .01f;
		v.brake = hold ? 0.f : f.brake * .01f;
		v.handbrake = hold || f.handbrake;
	}
	float duration() const { return clip->frames[clip->count - 1].ms; }
	bool advance(unsigned ms) {
		if (paused || !ms || !speed) return false;
		time += speed * ms;
		const float end = duration();
		if (loop) {
			if (time >= end || time < 0) time -= floorf(time / end) * end;
		} else if (time >= end || time <= 0) {
			time = time >= end ? end : 0;
			index = time ? clip->count - 2 : 0;
			return true;
		}
		while (index + 2 < clip->count && clip->frames[index + 1].ms <= time) ++index;
		while (index && clip->frames[index].ms > time) --index;
		return false;
	}
	// CVehicleRecording::SkipForwardInRecording uses horizontal distance.
	void skip(float distance) {
		if (!distance || !isfinite(distance)) return;
		const int dir = distance > 0 ? 1 : -1;
		const Frame* f = clip->frames;
		int i = index + (dir < 0 && time > f[index].ms);
		float left = fabsf(distance);
		while (left > 0 && i + dir >= 0 && i + dir < clip->count) {
			const float x = f[i].pos[0] - f[i + dir].pos[0], y = f[i].pos[1] - f[i + dir].pos[1];
			left -= sqrtf(x*x + y*y);
			i += dir;
		}
		time = f[i].ms;
		index = i == clip->count - 1 ? i - 1 : i;
	}
	void sample(float pos[3], float right[3], float forward[3], float velocity[3]) const {
		const Frame& a = clip->frames[index];
		const Frame& b = clip->frames[index + 1];
		const float t = (time - a.ms) / (b.ms - a.ms);
		for (int k = 0; k < 3; ++k) {
			pos[k] = a.pos[k] + (b.pos[k] - a.pos[k]) * t;
			right[k] = (a.right[k] + (b.right[k] - a.right[k]) * t) / 127.f;
			forward[k] = (a.forward[k] + (b.forward[k] - a.forward[k]) * t) / 127.f;
			velocity[k] = paused ? 0 : (a.velocity[k] + (b.velocity[k] - a.velocity[k]) * t) * speed / 16383.5f;
		}
	}
};

}
