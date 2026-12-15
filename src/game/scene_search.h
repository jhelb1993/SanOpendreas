#pragma once

#include "../../platform/nds/assets/ds_formats.h"
#include <math.h>
#include <stdio.h>

namespace world {

// Scan the destination without replacing the sectors used by physics and draw.
// Retain indices only, so area resets and slot eviction cannot leave dangling pointers.
struct SceneSearch {
	static constexpr int Capacity = 12, Batch = 32;
	struct Candidate { uint16_t model, key; };
	Candidate candidates[Capacity];
	int cx, cy, x, y, z, aheadX, aheadY;
	uint32_t first;
	uint16_t remaining;
	uint8_t sector, count, collisionCursor, retries, ticks, bestReady, stalled;
	bool collisionOnly;

	bool start(const ds::WorldHeader& h, float px, float py, float pz, bool col, float heading = 0, bool directional = false) {
		*this = {};
		if (!h.sectorSize || !isfinite(px) || !isfinite(py) || !isfinite(pz) || !isfinite(heading) ||
		    fabsf(px)>32767 || fabsf(py)>32767 || fabsf(pz)>32767) return false;
		cx = int(floorf((px - h.originX) / h.sectorSize));
		cy = int(floorf((py - h.originY) / h.sectorSize));
		if (unsigned(cx) >= h.gridW || unsigned(cy) >= h.gridH) return false;
		x = int(px * 16); y = int(py * 16); z = int(pz * 16);
		collisionOnly = col;
		if (directional) {
			const float rad = fmodf(heading,360.f) * .01745329252f;
			aheadX = int(-512 * sinf(rad));
			aheadY = int(512 * cosf(rad));
		}
		ticks = 120;
		return true;
	}

	void consider(const ds::WorldInstance& in, unsigned radius, bool entity = false) {
		const int dx = (in.pos[0] >> 8) - x, dy = (in.pos[1] >> 8) - y;
		const int dz = collisionOnly && !entity ? 0 : (in.pos[2] >> 8) - z;
		if (dx < -4096 || dx > 4096 || dy < -4096 || dy > 4096 || dz < -4096 || dz > 4096) return;
		const int ax = dx - aheadX, ay = dy - aheadY;
		const int here = dx*dx + dy*dy + dz*dz;
		const int ahead = ax*ax + ay*ay + dz*dz;
		// Keep objects at the origin in contention even for a directional load.
		const unsigned d2 = unsigned(here < ahead ? here : ahead) >> 8;
		if (radius > 128) radius = 128;
		if (!entity && d2 > (48 + radius)*(48 + radius)) return;
		const unsigned key = d2 > radius*radius ? d2 - radius*radius : 0;
		int i = 0;
		while (i < count && candidates[i].model != in.model) ++i;
		if (i < count && candidates[i].key <= key) return;
		if (i == Capacity) {
			if (key >= candidates[i-1].key) return;
			--i;
		} else if (i == count) ++count;
		while (i && candidates[i-1].key > key) {
			candidates[i] = candidates[i-1];
			--i;
		}
		candidates[i] = {in.model, uint16_t(key)};
	}

	// One directory entry and at most 1280 bytes of placements per service tick.
	template<class Visit>
	bool scan(FILE* file, const ds::WorldHeader& h, ds::WorldInstance* buf, Visit visit) {
		if (!remaining) {
			// Centre first, then the eight neighbours.
			const int n = sector == 0 ? 4 : sector <= 4 ? sector - 1 : sector;
			const int sx = cx + n%3 - 1, sy = cy + n/3 - 1;
			++sector;
			if (unsigned(sx) >= h.gridW || unsigned(sy) >= h.gridH) return true;
			ds::WorldSector ws;
			if (fseek(file, h.sectorsOffset + (sy*h.gridW + sx)*sizeof ws, SEEK_SET) ||
			    fread(&ws,sizeof ws,1,file) != 1 || ws.first > h.numInstances ||
			    ws.count > h.numInstances - ws.first) return false;
			first = ws.first;
			remaining = ws.count;
		}
		if (!remaining) return true;
		const unsigned n = remaining < Batch ? remaining : Batch;
		if (fseek(file,h.instancesOffset + first*sizeof *buf,SEEK_SET) ||
		    fread(buf,sizeof *buf,n,file) != n) return false;
		for (unsigned i=0; i<n; ++i) visit(buf[i]);
		first += n;
		remaining -= n;
		return true;
	}
	bool contains(uint16_t model) const {
		for (int i=0; i<count; ++i) if (candidates[i].model == model) return true;
		return false;
	}
	bool scanning() const { return sector < 9 || remaining; }
};

// One extra DWLD cursor for script actors. Different destinations queue on
// the caller's hold, while colocated actors can share the same scan.
struct EntityCollisionSearch {
	SceneSearch search;
	uint16_t serial;
	uint8_t idle;

	// NPCs poll before world::update, cars after it. Allow either order and
	// stop reading if the last owner cancels or is removed.
	void serviceOwners() {
		if (search.ticks && ++idle > 2) search.ticks = 0;
	}

	template<class Resident>
	bool verify(Resident resident) {
		for (int i=0; i<search.count; ++i) {
			if (resident(search.candidates[i].model)) continue;
			search.collisionCursor = i;
			return false;
		}
		return true;
	}

	bool poll(const ds::WorldHeader& h, float x, float y, float z, uint16_t& ticket) {
		if (ticket) {
			if (ticket != serial || !search.ticks) return false;
			idle = 0;
			return true;
		}
		if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return false;
		if (search.ticks) {
			if (fabsf(x - search.x / 16.f) > 1 || fabsf(y - search.y / 16.f) > 1 ||
			    fabsf(z - search.z / 16.f) > 1)
				return true; // busy with another point, retry without a ticket
		} else {
			if (!search.start(h,x,y,z,true)) return false;
			if (!++serial) ++serial;
		}
		idle = 0;
		ticket = serial;
		return true;
	}
};

} // namespace world
