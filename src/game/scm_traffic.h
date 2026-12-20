#pragma once

#include <math.h>
#include <stdint.h>
#include "game/ped_types.h"

namespace scm {

// CTaskComplexCarDriveToPoint. Independent of CAutoPilot's traffic style.
enum class DriveMode : uint8_t { Normal, Accurate, Straightline, Racing, Passing };
constexpr float arrivalRadius(DriveMode mode) {
	return mode==DriveMode::Accurate ? .6f : mode==DriveMode::Racing ? 3.f : 2.f;
}

// DS speeds in metres per 1/50 s step. Keep a bounded top speed
// even when a script supplies a PC highway speed.
constexpr float maxCruise=20.f;
inline float cruiseSpeed(float metresPerSecond) {
	return fminf(maxCruise,fmaxf(0.f,metresPerSecond))*.02f;
}

// CCarCtrl::SlowCarDownForOtherCar. Reduce the target before the
// emergency stopping gap. Speed error matters more than absolute speed.
inline float followingSpeed(float cruise,float gap,float stop,float own,float other,int mode,bool convoy) {
	if (gap<=stop) return 0.f;
	other=fmaxf(0.f,other);
	const float closing=fmaxf(0.f,own-other);
	if (convoy) {
		const float spacing=8.f+fmaxf(0.f,own)*25.f;
		return fminf(cruise,fmaxf(0.f,other+(gap-spacing)*.015f));
	}
	const float margin=gap-stop;
	const float headway=mode==1 ? .035f : mode==2 || mode==5 || mode==6 ? .045f : .021f;
	return fminf(cruise,fmaxf(0.f,other+margin*headway-closing*.35f));
}

// CAutoPilot temporary controls. Count simulation ticks, independently of
// the mission thread, so a WAIT cannot leave the driver stuck in reverse.
struct TempDrive {
	uint32_t ticks;
	uint8_t action;
	uint16_t phase;
	void set(int id,int ms) {
		if (id<=0 || id==2 || id>23 || !ms) { *this={}; return; }
		action=id;
		phase=0;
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
		case 4: case 5: case 6:
			pad.handbrake=true;
			pad.steer=action==6 ? 0 : action==4 ? -1 : 1;
			break;
		case 10: case 11: case 20: case 21: {
			const int side=action==10 || action==20 ? -1 : 1;
			pad.steer=phase<18 ? side : phase<36 ? -side : 0;
			if (action>=20 && phase>=18) {
				pad.handbrake=true;
				if (speed>.02f) pad.brake=1;
			} else pad.accel=1;
			break;
		}
		default:
			pad.accel=1;
			if (action==7 || action==17) pad.steer=-1;
			if (action==8 || action==18) pad.steer=1;
			if (action==15) pad.pitch=1;
			if (action==23) pad.steer=steer;
			break;
		}
	}
	void tick() {
		if (ticks && phase<UINT16_MAX) ++phase;
		if (ticks && ticks!=UINT32_MAX && !--ticks) *this={};
	}
};

// Longitudinal clearance used by both steering and GET_CAR_BLOCKING_CAR.
inline bool inLane(const float* p,const float* f,const float* right,const float* other,
                   const float* direction,float& gap,float& side,bool& opposing,float halfLength=0.f) {
	if (fabsf(p[2]-other[2])>3.f) return false;
	const float dx=other[0]-p[0],dy=other[1]-p[1];
	const float ahead=dx*f[0]+dy*f[1];
	if (ahead<=0 || ahead>=gap) return false;
	opposing=f[0]*direction[0]+f[1]*direction[1]<-.75f;
	const float lateral=dx*right[0]+dy*right[1];
	// A long vehicle across the road may occupy our lane even if its
	// centre is in the next lane. Keep the parallel lane threshold.
	const float cross=fabsf(right[0]*direction[0]+right[1]*direction[1]);
	const float width=fmaxf(opposing ? 2.3f : 3.2f,1.f+halfLength*cross);
	if (fabsf(lateral)>=width) return false;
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
	float scale(bool passing=false) const {
		const float offset = mode == Fast ? 0.8f : mode == Slow ? 1.65f : 1.f;
		return against && passing ? -offset : offset;
	}
};

enum class Escort : uint8_t { Left, Right, Rear, Front };

// eCarMission, road orders which reuse an existing destination.
constexpr bool coordinateMission(int m) {
	return m==8 || m==9 || (m>=12 && m<=14) || m==33 ||
	       m==45 || m==46 || m==49 || m==50;
}
constexpr bool parkingMission(int m) { return m==45 || m==46 || m==49 || m==50; }
constexpr bool planeMission(int m) {
	return m==22 || (m>=35 && m<=37) || m==57 || m==59 || m==62 || m==63;
}
constexpr bool heliMission(int m) {
	return m==20 || m==23 || (m>=38 && m<=42) || m==47 || m==48 || m==51 || m==56 || m==58;
}
constexpr bool formationMission(int m) {
	return (m>=27 && m<=32) || m==52 || m==53 || (m>=65 && m<=68);
}
constexpr Escort formationSide(int m) {
	if (m==28) return Escort::Front;
	if (m==27 || m==52 || m==53) return Escort::Rear;
	return Escort(m>=65 ? m-65 : m-29);
}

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
	if (speed < .25f) {
		const float d2=dx*dx+dy*dy;
		return {x,y,d2<=4.f ? 0.f : fminf(10.f,sqrtf(d2))};
	}
	// Shorten the look-ahead when out of line to avoid cutting a bend.
	const float aim=fmaxf(3.f,fminf(12.f,4.f+speed)-lateral*.6f);
	const float desired = speed + behind * .8f + fminf(2.f, lateral * .5f);
	return {x + forward[0] * aim, y + forward[1] * aim, fminf(10.f, fmaxf(0.f, desired))};
}

// CBoat::ProcessControl. A tangent plus radial correction keeps the
// steering point on a moving orbit even if both origins initially match.
inline EscortGoal boatGoal(const float* from,const float* pos,bool circle,float speed) {
	const float dx=from[0]-pos[0],dy=from[1]-pos[1];
	const float d=sqrtf(dx*dx+dy*dy);
	const float x=d>.01f ? dx/d : 1.f,y=d>.01f ? dy/d : 0.f;
	if (!circle) return {pos[0]+5*x,pos[1]+5*y,d>7 ? speed : 0.f};
	return {pos[0]+16*x-10*y,pos[1]+16*y+10*x,speed};
}

// CCarCtrl pursuit steering. Velocity is in metres per 1/50 s tick.
// Aim further ahead on approach and reduce prediction near the target.
inline EscortGoal pursuitGoal(int mission,const float* from,const float* pos,const float* fwd,
                              const float* velocity,float speed) {
	const float dx=pos[0]-from[0],dy=pos[1]-from[1];
	const float d2=dx*dx+dy*dy;
	const bool far=mission==2 || mission==4 || mission==15 || mission==17 || mission==43;
	const bool block=mission==4 || mission==5 || mission==17 || mission==18 || mission==26;
	const bool approach=mission==43 || mission==44;
	const float ticks=fminf(far ? 50.f : 25.f,d2*.125f);
	float ahead=block ? 6.f : 0.f;
	if (mission==26 && dx*fwd[0]+dy*fwd[1]<-6.f) ahead=-4.f;
	if (mission==24 || mission==25) speed=fminf(speed,3.f);
	if (approach) speed=d2<=36.f ? 0.f : fminf(speed,(d2-36.f)*.08f);
	if (block && d2<100.f && fabsf(dx*fwd[0]+dy*fwd[1]+ahead)<2.f &&
	    fabsf(dx*fwd[1]-dy*fwd[0])<2.f) speed=0.f;
	return {pos[0]+velocity[0]*ticks+ahead*fwd[0],pos[1]+velocity[1]*ticks+ahead*fwd[1],speed};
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
		// Merge only when the union is another box on the node grid.
		bool merge(const Box& other) {
			if (cars!=other.cars || mode!=other.mode) return false;
			int axis=-1;
			for (int k=0;k<3;++k) {
				if (lo[k]==other.lo[k] && hi[k]==other.hi[k]) continue;
				if (axis>=0 || lo[k]>other.hi[k]+1 || hi[k]+1<other.lo[k]) return false;
				axis=k;
			}
			if (axis>=0) {
				if (other.lo[axis]<lo[axis]) lo[axis]=other.lo[axis];
				if (other.hi[axis]>hi[axis]) hi[axis]=other.hi[axis];
			}
			return true;
		}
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
		// Only combine the most recent command for this graph. Crossing
		// a different mode could change the priority of overlapping areas.
		for (int i=count-1; i>=0; --i) {
			if (boxes[i].cars!=cars) continue;
			if (boxes[i].mode==mode && boxes[i].covers(b)) return;
			b.merge(boxes[i]);
			break;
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
		if (!isfinite(x) || !isfinite(y) || !isfinite(z) || fabsf(x)>4096 || fabsf(y)>4096) return;
		for (int i=0; i<count; ++i)
			if (marks[i].x==x && marks[i].y==y && marks[i].z==z) return;
		if (count < 24) marks[count++] = {x,y,z,-1};
	}
	bool blocked(int node) const {
		for (int i=0; i<count; ++i) if (node>=0 && marks[i].node == node) return true;
		return false;
	}
	template<class Lookup> void resolve(float x,float y,Lookup lookup) {
		for (int i=0; i<count; ++i) {
			auto& m = marks[cursor];
			if (++cursor == count) cursor = 0;
			if (m.node >= 0) continue;
			const float dx=m.x-x, dy=m.y-y;
			if (dx*dx+dy*dy > 100.f*100.f) continue;
			const int node=lookup(m.x,m.y,m.z);
			if (node>=0 && blocked(node)) {
				m=marks[--count];
				if (cursor>=count) cursor=0;
			} else m.node=node;
			break;
		}
	}
};

// CTrain script speeds are metres per second. The track uses 50 Hz units.
// CTrain::InitTrains. Each stock type has a fixed order, including
// the second freight locomotive at the end of type 12.
constexpr int trainModel(unsigned type,unsigned index) {
	constexpr uint8_t lengths[]={5,3,3,4,3,4,3,3,2,1,2,3,5,6,1,1};
	if (type>=sizeof lengths || index>=lengths[type]) return -1;
	if (type==8 || type==9 || type==14) return 449;
	if (type==1 || type==2 || type==4 || type==5 || type==7 || type==11 || type==15)
		return index ? 570 : 538;
	return !index || (type==12 && index==4) ? 537 : 569;
}

struct TrainControl {
	bool reverse, cruising;
	float target;
	static float approach(float speed,float gap) {
		// v^2 = 2as, with 3 m/s^2 service braking. Keep crawling until
		// the final physics step can advance exactly to the stop.
		const float limit2=gap*(6.f/2500.f);
		return speed*speed<=limit2 ? speed : copysignf(fmaxf(.005f,sqrtf(fmaxf(0.f,limit2))),speed);
	}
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

// Snapshot the appropriate loaded group once per 09B2, without pinning slots.
// The rejected entries retain their weight for all ten draws.
struct LoadedCarChoices {
	#ifdef ARM9
	static constexpr int Capacity = 4;
#else
	static constexpr int Capacity = 9; // Three permanent cars plus six streamed models.
#endif
	struct Choice { uint16_t model; int8_t cls; uint8_t weight; };
	Choice cars[Capacity];
	unsigned count = 0, total = 0, retiring = 0;
	bool normalOnly;

	explicit LoadedCarChoices(bool normal) : normalOnly(normal) {}
	void add(int model, int cls, int weight, bool phaseOut) {
		// Normal, poor family, rich family and motorbike.
		if (normalOnly && cls != 0 && cls != 1 && cls != 2 && cls != 8) return;
		if (model < 0 || model > UINT16_MAX || weight <= 0 || weight > 255 || count >= Capacity) return;
		for (unsigned i = 0; i < count; ++i) if (cars[i].model == model) return;
		if (phaseOut) retiring |= 1u << count;
		cars[count++] = {uint16_t(model), int8_t(cls), uint8_t(weight)};
		total += weight;
	}

	// CLoadedCarGroup::PickRandomCar. Scale the VM's 15-bit draw as
	// CGeneral::GetRandomNumberInRange does, including the original tie rule.
	template<class Random>
	int pick(const TrafficRules& traffic, Random random, int& cls) const {
		cls = -1;
		if (!total) return -1;
		for (int attempt = 0; attempt < 10; ++attempt) {
			unsigned ticket = (random() * total) >> 15;
			for (unsigned i = 0; i < count; ++i) {
				const auto& car = cars[i];
				if (ticket > car.weight) { ticket -= car.weight; continue; }
				if ((retiring & (1u << i)) || traffic.blocked(car.model)) break;
				cls = car.cls;
				return car.model;
			}
		}
		return -1;
	}
};

}
