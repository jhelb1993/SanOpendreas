#pragma once

#include <math.h>
#include "game/ped_types.h"

namespace veh {

// Local lane coordinates in metres, desired speed in m/s. A vehicle on a
// bridge or in the next lane must not stop traffic on the current road.
inline float yieldSpeed(float desired,float ahead,float across,float height,float gap,float width) {
    if (ahead<=0 || fabsf(across)>=width || fabsf(height)>=2) return desired;
    return fminf(desired,fmaxf(0,(ahead-gap)*1.2f));
}


// CTrafficLights::LightForCars1/2. Convert 60 Hz ticks to 2 ms units
// of the game clock. Reduce before multiplying
// so the fractional tick at the end of each cycle never accumulates.
enum class Light : uint8_t { Green, Amber, Red, Off };
inline Light trafficPhase(uint32_t ticks,bool eastWest) {
	const unsigned t=((ticks%49152u)*25u/3u)&16383u;
	const unsigned start=eastWest ? 6000u : 0u;
	if (t<start || t>=start+6000u) return Light::Red;
	return t<start+5000u ? Light::Green : Light::Amber;
}
// CGameLogic::LaRiotsActiveHere uses the player position, not the signal.
constexpr bool riotTraffic(bool enabled,float x,float y,float z) {
	return enabled && z<=950.f && ((x>=1620 && x<=2824 && y>=-2178 && y<=-1067) ||
	                                (x>=157 && x<=1630 && y>=-1950 && y<=-1192));
}
// CTrafficLights::LightForCars1_Visual / LightForCars2_Visual.
// Drivers see green while the lamps flash amber every 1024 ms.
inline Light visiblePhase(uint32_t ticks,bool eastWest,bool riots) {
	if (!riots) return trafficPhase(ticks,eastWest);
	return ((ticks%3072u)*25u/1536u)&1u ? Light::Off : Light::Amber;
}

// Stable priority on unsignalled roads. An occupied crossing or a car
// committed before a phase change takes precedence over a new arrival.
inline bool crossingPriority(float d2,float alignment,float approach,bool committed,
                             bool earlier,bool playerMoving) {
	return d2<=121.f && fabsf(alignment)<=.75f &&
	       (d2<25.f || (approach<0 && (committed || earlier || playerMoving)));
}

// CTrafficLights::ShouldCarStopForLight. Committed vehicles clear the junction.
constexpr bool stopForLight(Light light) { return light!=Light::Green; }
inline float approachSpeed(float d2) {
	return d2<=49.f ? 0.f : d2<81.f ? .021f : d2<144.f ? .045f : .075f;
}
inline bool passWindow(float gap,float remaining2,float speed,bool oncoming) {
	return !oncoming && speed<.01f && speed>-.01f && gap>=6.f && gap<=14.f && remaining2>900.f;
}


// CCarCtrl traffic behaviour at 60 Hz. One short horn per stationary queue.
struct QueueWait {
	uint8_t ticks;
	void step(bool blocked) {
		if (!blocked) ticks=0;
		else if (ticks<255) ++ticks;
	}
	bool horn(unsigned style) const {
		const unsigned start=style==2 ? 100 : style==1 ? 135 : 180;
		return ticks>=start && ticks<start+15;
	}
};
inline float streetSpeed(unsigned style) {
	return style==2 ? .115f : style==1 ? .1f : style==6 ? .08f : .09f;
}
inline bool slowPass(unsigned style,float gap,float remaining2,float speed,bool opposing) {
	return (style==1 || style==2 || style==5) && !opposing && speed>=.01f &&
	       speed<.055f && gap>=8.f && gap<=15.f && remaining2>45.f*45.f;
}

// Path cells are paged. Keep coordinates rather than pointers into the graph.
struct TrafficRoute {
	// One path quantisation step below the pavement on typical city roads.
	static constexpr float surfaceOffset = .125f;
	int16_t ax, ay, bx, by, nx, ny;
	bool valid, hasNext, bend;
	float length, laneX, laneY, targetX, targetY, corner, offsetX, offsetY;

	bool segment(const peddata::PathNode& a, const peddata::PathNode& b) {
		if (valid && ax == a.x && ay == a.y && bx == b.x && by == b.y) return true;
		valid = hasNext = false;
		ax = a.x; ay = a.y; bx = b.x; by = b.y;
		const float sx = (bx - ax) * 0.125f, sy = (by - ay) * 0.125f;
		length = sqrtf(sx * sx + sy * sy);
		if (length < 1.0f) return false;
		laneX = sy * 1.35f / length;
		laneY = -sx * 1.35f / length;
		targetX = bx * 0.125f + laneX;
		targetY = by * 0.125f + laneY;
		valid = true;
		return true;
	}

	// Project onto the centreline so lane offsets don't change elevation.
	float height(const peddata::PathNode& a, const peddata::PathNode& b, float x, float y) const {
		if (!valid || a.z == b.z) return a.z * .125f;
		const float along = (x - ax * .125f) * (bx - ax) + (y - ay * .125f) * (by - ay);
		const float t = along * .125f / (length * length);
		return (a.z + (b.z - a.z) * (t < 0.f ? 0.f : t > 1.f ? 1.f : t)) * .125f;
	}

	float lookAhead(const peddata::PathNode* next, float distance2, float& tx, float& ty) {
		if (!next) return 0.0f;
		if (!hasNext || nx != next->x || ny != next->y) {
			nx = next->x; ny = next->y;
			hasNext = true;
			const float dx = (nx - bx) * 0.125f, dy = (ny - by) * 0.125f;
			const float nl = sqrtf(dx * dx + dy * dy);
			bend = nl > 1.0f;
			if (bend) {
				const float sx = (bx - ax) * 0.125f, sy = (by - ay) * 0.125f;
				const float turn = 1.0f - (sx * dx + sy * dy) / (length * nl);
				corner = turn < 0.0f ? 0.0f : turn > 2.0f ? 2.0f : turn;
				offsetX = (dx * 4.0f + dy * 1.35f) / nl - laneX;
				offsetY = (dy * 4.0f - dx * 1.35f) / nl - laneY;
			}
		}
		if (!bend) return 0.0f;
		// Caller advances the route below 3 m. Beyond 12 m the blend is zero.
		if (distance2 < 144.0f) {
			const float blend = (12.0f - sqrtf(distance2)) / 9.0f;
			tx += offsetX * blend;
			ty += offsetY * blend;
		}
		return corner;
	}
};

}
