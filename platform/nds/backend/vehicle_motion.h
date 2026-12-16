#pragma once

#include <stddef.h>
#include "game/fx.h"

namespace veh {

// Local wheel endpoints share X and Y. Keep both rotated displacements
// for contact interpolation and both map coordinates for the segment cast.
struct WheelRay {
	fx::V a, b;
	int32_t wa[3], wb[3];
};
static_assert(sizeof(fx::V) == 12 && offsetof(WheelRay, b) == 12 &&
              offsetof(WheelRay, wa) == 24 && offsetof(WheelRay, wb) == 36);

struct AxleGrip {
	fx::q traction, springLoad, bias;
};
struct WheelDemand {
	fx::q drive, brake, adhesion;
	unsigned contacts;
	fx::q speed, forward, right;
};
static_assert(sizeof(AxleGrip) == 12 && sizeof(WheelDemand) == 28 &&
              offsetof(WheelDemand, contacts) == 12 && offsetof(WheelDemand, speed) == 16);

struct Gear;
extern "C" {
unsigned vehHydraulicStep(uint8_t* actual, const uint8_t* target, unsigned manual, unsigned rate);
// On false, discard the partial output and use the scalar conversion.
bool vehImportMotion(const float* position, fx::wp* world, fx::V* axesAndSpeed);
uint64_t vehCarSteer(fx::q current, fx::q target, fx::q speed, fx::q lock);
void vehSteerAxes(fx::V* forward, fx::V* right, fx::q sine, fx::q cosine);
unsigned vehSelectGear(const Gear*, unsigned current, fx::q gas, fx::q speed, unsigned count);
fx::q vehDriveAcceleration(fx::q base, fx::q gas, fx::q ratio, fx::q* inertia, fx::q engineInertia);
fx::q vehSpringImpulse(const fx::V* down, const fx::V* normal, fx::q stress, fx::q force,
                       fx::q bias, fx::V* impulse);
fx::q vehTyreGrip(const AxleGrip*, fx::q surface, fx::q compression, unsigned burst);
bool vehWheelDemand(const fx::V* forward, const fx::V* right, const fx::V* speed, WheelDemand*);
void vehWheelRay(const fx::V* axes, const fx::wp* position, const fx::V* start,
                 fx::q endZ, WheelRay* ray);
void vehPositionCu(const fx::wp*, const fx::V*, int32_t*);
void vehRotate(const fx::V*, const fx::V*, fx::V*);
void vehRotateMany(const fx::V*, const fx::V*, fx::V*, unsigned);
}

}
