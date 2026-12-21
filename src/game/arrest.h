#pragma once

#include <stdint.h>

// Ambient CTaskSimpleArrestPed. Scripted arrests have their own SCM rules.
namespace arrest {

constexpr bool stationary(bool driving,float speed) { return speed<(driving ? .35f : .5f); }

// Vehicle velocity is stored in metres per 1/50 s simulation step.
inline bool stopped(const float velocity[3]) {
	constexpr float limit = 0.35f / 50.f;
	return velocity[0]*velocity[0] + velocity[1]*velocity[1] + velocity[2]*velocity[2] < limit*limit;
}

struct Hold {
	uint8_t ticks;
	bool driver;

	bool inReach(bool inVehicle, float dx, float dy, float dz) const {
		const float radius = inVehicle ? 1.f : 1.45f;
		return dz > -1.25f && dz < 1.25f && dx*dx + dy*dy <= radius*radius;
	}

	// Require one uninterrupted attempt by the same officer.
	bool advance(bool inVehicle, int dt) {
		if (driver != inVehicle) ticks = 0;
		driver = inVehicle;
		const int total = ticks + dt;
		if (total >= (driver ? 120 : 45)) {
			ticks = 0;
			return true;
		}
		ticks = (uint8_t)total;
		return false;
	}
};

}
