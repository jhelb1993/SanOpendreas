#pragma once

#include <math.h>
#include <stdint.h>
#include "game/ped_types.h"

namespace scm {

// CAutoPilot temporary controls. Count simulation ticks, independently of
// the mission thread, so a WAIT cannot leave the driver stuck in reverse.
struct TempDrive {
	uint32_t ticks;
	uint8_t action;
	void set(int id,int ms) {
		if (id<=0 || id==2 || id>23 || !ms) { *this={}; return; }
		action=id;
		ticks=ms<0 ? UINT32_MAX : uint32_t((int64_t(ms)*60+999)/1000);
	}
	template<class Pad> void controls(Pad& pad,float speed) const {
		const float steer=pad.steer;
		pad={};
		switch (action) {
		case 1: case 12: case 19:
			pad.handbrake=true;
			if (speed>.02f) pad.brake=1;
			break;
		case 3: case 13: case 14: case 22:
			pad.brake=1;
			pad.steer=action==13 ? -1 : action==14 ? 1 : 0;
			break;
		case 4: case 5: case 6: case 20: case 21:
			pad.handbrake=true;
			pad.steer=action==6 ? 0 : action==4 || action==20 ? -1 : 1;
			break;
		default:
			pad.accel=1;
			if (action==7 || action==10 || action==17) pad.steer=-1;
			if (action==8 || action==11 || action==18) pad.steer=1;
			if (action==15) pad.pitch=1;
			if (action==23) pad.steer=steer;
			break;
		}
	}
	void tick() {
		if (ticks && ticks!=UINT32_MAX && !--ticks) action=0;
	}
};

// Longitudinal clearance used by both steering and GET_CAR_BLOCKING_CAR.
inline bool inLane(const float* p,const float* f,const float* right,const float* other,
                   const float* direction,float& gap,float& side,bool& opposing) {
	if (fabsf(p[2]-other[2])>3.f) return false;
	const float dx=other[0]-p[0],dy=other[1]-p[1];
	const float ahead=dx*f[0]+dy*f[1];
	if (ahead<=0 || ahead>=gap) return false;
	opposing=f[0]*direction[0]+f[1]*direction[1]<-.75f;
	const float lateral=dx*right[0]+dy*right[1];
	if (fabsf(lateral)>=(opposing ? 2.3f : 3.2f)) return false;
	gap=ahead; side=lateral;
	return true;
}

// CCarCtrl lane preferences. The DS graph stores a centreline per link.
struct LanePolicy {
	enum Mode : uint8_t { Normal, Fast, Slow };
	Mode mode;
	bool against;
	void set(int op, bool enabled) {
		if (op == 0x073B) { against = enabled; return; }
		const Mode requested = op == 0x0466 ? Fast : Slow;
		if (enabled) mode = requested;
		else if (mode == requested) mode = Normal;
	}
	float scale() const {
		const float offset = mode == Fast ? 0.8f : mode == Slow ? 1.65f : 1.f;
		return against ? -offset : offset;
	}
};

enum class Escort : uint8_t { Left, Right, Rear, Front };

struct EscortGoal {
	float x, y, speed;
};

// CCarCtrl escort missions. Work in the lead car's local axes. The steering
// point leads the slot, while the speed controller tracks the slot itself.
inline EscortGoal escortGoal(Escort side, const float* follower, const float* pos,
                             const float* right, const float* forward, float speedFwd, float rearGap=10.f) {
	const float across = side == Escort::Left ? -4.f : side == Escort::Right ? 4.f : 0.f;
	const float along = side == Escort::Rear ? -rearGap : side == Escort::Front ? 10.f : 0.f;
	const float x = pos[0] + across * right[0] + along * forward[0];
	const float y = pos[1] + across * right[1] + along * forward[1];
	const float dx = x - follower[0], dy = y - follower[1];
	const float behind = dx * forward[0] + dy * forward[1];
	const float lateral = fabsf(dx * right[0] + dy * right[1]);
	const float speed = fmaxf(0.f, speedFwd * 50.f);
	// Slow down when ahead instead of turning back across the convoy.
	if (behind < -2.f && behind > -15.f && lateral < 5.f) return {x, y, 0.f};
	if (speed < .25f) return {x, y, dx*dx + dy*dy <= 4.f ? 0.f : 10.f};
	const float aim = fminf(12.f, 4.f + speed);
	const float desired = speed + behind * .8f + fminf(2.f, lateral * .5f);
	return {x + forward[0] * aim, y + forward[1] * aim, fminf(10.f, fmaxf(0.f, desired))};
}

// A scripted route must not depend on random draws made by other cars.
struct RouteRandom {
	uint32_t state;
	bool seeded;
	void seed(uint32_t value) { state = value; seeded = true; }
	uint32_t next() {
		state = state * 1664525u + 1013904223u;
		return state >> 8;
	}
};

// CPathFind::SwitchRoadsOffInArea. Keep changes independent of the paged
// DPED graph. The last matching box wins, including explicit restoration.
struct PathSwitches {
	enum Mode : uint8_t { Original, Open, Closed };
	struct Box {
		int16_t lo[3], hi[3];
		bool cars;
		Mode mode;
		bool covers(const Box& other) const {
			if (cars != other.cars) return false;
			for (int k = 0; k < 3; ++k)
				if (lo[k] > other.lo[k] || hi[k] < other.hi[k]) return false;
			return true;
		}
	};
	static constexpr int Capacity = 24;
	Box boxes[Capacity]{};
	uint32_t revision = 0;
	int count = 0;

	void change(bool cars, Mode mode, const float* coords) {
		Box b{};
		b.cars = cars;
		b.mode = mode;
		for (int k = 0; k < 3; ++k) {
			const float a = coords[k], z = coords[k+3];
			if (!isfinite(a) || !isfinite(z)) return;
			const float low = ceilf((a < z ? a : z) * 8.f);
			const float high = floorf((a < z ? z : a) * 8.f);
			if (low > high || low > 32767 || high < -32768) return;
			b.lo[k] = low < -32768 ? -32768 : (int16_t)low;
			b.hi[k] = high > 32767 ? 32767 : (int16_t)high;
		}
		int keep = 0;
		bool overlap = false;
		for (int i = 0; i < count; ++i) {
			const Box& old = boxes[i];
			if (b.covers(old)) continue;
			bool hit = old.cars == cars;
			for (int k = 0; k < 3; ++k)
				if (old.lo[k] > b.hi[k] || old.hi[k] < b.lo[k]) hit = false;
			overlap |= hit;
			boxes[keep++] = old;
		}
		if (keep == Capacity) return;
		count = keep;
		if (mode != Original || overlap) boxes[count++] = b;
		++revision;
	}

	void apply(peddata::PathNode& n, bool cars) const {
		n.flags = n.pad; // saved when the cell was read
		for (int i = count - 1; i >= 0; --i) {
			const auto& b = boxes[i];
			if (b.cars != cars || n.x < b.lo[0] || n.x > b.hi[0] || n.y < b.lo[1] ||
			    n.y > b.hi[1] || n.z < b.lo[2] || n.z > b.hi[2]) continue;
			const int mask = cars ? peddata::ROAD_SWITCHED_OFF : peddata::PATHNODE_SWITCHED_OFF;
			if (b.mode == Closed) n.flags |= mask;
			if (b.mode == Open) n.flags &= ~mask;
			return;
		}
	}
};

// CPathFind::MarkRoadNodeAsDontWander. Keep distant requests until the
// relevant cells stream in. Node indices remain stable across cell eviction.
struct WanderMarks {
	struct Mark { float x,y,z; int node; };
	Mark marks[24]{};
	uint8_t count = 0, cursor = 0;
	void add(float x, float y, float z) {
		for (int i=0; i<count; ++i)
			if (marks[i].x==x && marks[i].y==y && marks[i].z==z) return;
		if (count < 24) marks[count++] = {x,y,z,-1};
	}
	bool blocked(int node) const {
		for (int i=0; i<count; ++i) if (marks[i].node == node) return true;
		return false;
	}
	template<class Lookup> void resolve(float x,float y,Lookup lookup) {
		for (int i=0; i<count; ++i) {
			auto& m = marks[cursor];
			if (++cursor == count) cursor = 0;
			if (m.node >= 0) continue;
			const float dx=m.x-x, dy=m.y-y;
			if (dx*dx+dy*dy > 100.f*100.f) continue;
			m.node = lookup(m.x,m.y,m.z);
			break;
		}
	}
};

// CTrain script speeds are metres per second. The track uses 50 Hz units.
struct TrainControl {
	bool reverse, cruising;
	float target;
	float step(float speed, float acceleration) const {
		if (!cruising) return speed;
		const float diff = target-speed;
		return speed + (diff < -acceleration ? -acceleration : diff > acceleration ? acceleration : diff);
	}
};

struct TrafficRules {
	PathSwitches paths;
	bool emergency = true;
	int16_t forcedModel = -1;
	uint8_t suppressed[27]{}; // stock vehicle models 400..611
	bool blocked(int model) const {
		if (model < 400 || model > 611) return false;
		const unsigned bit = model - 400;
		return suppressed[bit >> 3] & (1u << (bit & 7));
	}
	void suppress(int model, bool state) {
		if (model < 400 || model > 611) return;
		const unsigned bit = model - 400;
		if (state) suppressed[bit >> 3] |= 1u << (bit & 7);
		else suppressed[bit >> 3] &= ~(1u << (bit & 7));
	}
	static bool policeModel(int model) {
		return model == 427 || model == 430 || model == 432 || model == 433 || model == 490 ||
		       model == 497 || model == 523 || model == 528 || model == 601 || (model >= 596 && model <= 599);
	}
	static bool emergencyModel(int model) {
		return model == 407 || model == 416 || model == 427 || model == 490 ||
		       model == 528 || model == 523 || model == 601 || (model >= 596 && model <= 599);
	}
};

}
