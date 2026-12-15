// Exercise the actual fixed-point solver, including the published pose.
// See ARCHITECTURE.md section 6d for the host build.
#include "game/vehicleint.h"
#include <assert.h>
#include <initializer_list>
#include <stdio.h>

using namespace veh;
using fx::F;
using fx::ONE;

static Car vehicle(bool bike) {
	Car c{};
	c.v.cls = bike ? CLS_BIKE : CLS_AUTOMOBILE;
	c.v.type = bike ? vehdata::VEH_BMX : vehdata::VEH_CAR;
	c.h.mass = bike ? 100.f : 1500.f;
	c.k.kTurn = bike ? ONE : F(0.4);
	c.radius = bike ? F(1.6) : F(3.3);
	c.right.x = c.fwd.y = c.up.z = ONE;
	c.bmax = bike ? V{F(.3), F(.9), F(.55)} : V{ONE, F(2.5), F(.7)};
	c.bmin = -c.bmax;
	c.lineStart[vehmdl::WHEEL_FL].y = F(.6);
	c.lineStart[vehmdl::WHEEL_RL].y = -F(.6);
	c.wheelR[0] = c.wheelR[1] = F(.3);
	for (int i = -1; i <= 1; ++i) {
		if (bike) {
			c.sph[c.numSph] = {0, i * F(.6), 0};
			c.sphR[c.numSph++] = F(.3);
		} else {
			for (int side = -1; side <= 1; side += 2) {
				c.sph[c.numSph] = {side * F(.4), i * F(1.9), F(.1)};
				c.sphR[c.numSph++] = F(.6);
			}
		}
	}
	if (!bike) {
		for (int i = -1; i <= 1; i += 2) {
			c.sph[c.numSph] = {0, i * F(.75), F(.1)};
			c.sphR[c.numSph++] = F(.6);
		}
	}
	return c;
}

static void sideHit(bool reverse, q along) {
	Car bike = vehicle(true), car = vehicle(false);
	bike.right = {0, -ONE, 0};
	bike.fwd = {ONE, 0, 0};
	bike.pos[0] = -F(1.75);
	bike.pos[1] = along;
	bike.move.x = F(.32);
	car.v.asleep = true;
	publish(bike);
	publish(car);
	if (reverse) physPair(car, bike);
	else physPair(bike, car);
	assert(car.pos[0] - bike.pos[0] >= F(1.899));
	assert(bike.move.x < F(.05) && car.move.x > 0 && !car.v.asleep);
	assert(bike.move.z == 0 && car.move.z == 0);
	assert(car.v.pos[0] - bike.v.pos[0] > 1.898f && bike.v.speedFwd < .05f);
}

static void railTests() {
	Car train = vehicle(false);
	train.v.cls = CLS_TRAIN;
	train.bmax = {F(1.5), F(12), F(2)};
	train.bmin = -train.bmax;
	train.radius = F(13);
	train.move.y = F(.28);
	for (bool bike : {false, true}) {
		Car c = vehicle(bike);
		c.pos[0] = F(2.4);
		c.pos[1] = F(7);
		for (int i = 0; i < 60; ++i) {
			c.move.x = -F(.3);
			c.pos[0] += fx::mul(c.move.x, TS);
			physPair(c, train);
			assert(c.pos[0] >= (bike ? F(1.799) : F(2.499)));
		}
		assert(c.impactJ > 0 && train.pos[0] == 0);
	}
	Car car = vehicle(false);
	car.pos[1] = F(14.3);
	car.v.asleep = true;
	physPair(train, car);
	assert(!car.v.asleep && car.move.y > 0 && car.v.pos[1] > 14.49f);
	assert(train.pos[1] == 0 && train.move.y == F(.28) && train.impactJ == 0);
	car = vehicle(false);
	car.pos[2] = F(4);
	physPair(train, car);
	assert(car.pos[2] == F(4) && car.move.y == 0);

	// The leading BMX sphere has crossed the side face during a fast step.
	train.fwd = {-ONE, 0, 0};
	train.right = {0, ONE, 0};
	train.move = {-F(.28), 0, 0};
	Car bike = vehicle(true);
	bike.pos[0] = F(8);
	bike.pos[1] = -F(1.8);
	bike.move.y = F(.65);
	physPair(train, bike);
	assert(bike.pos[1] <= -F(2.399) && bike.move.y < 0);
	assert(train.pos[1] == 0 && train.move.x == -F(.28));
}

int main() {
	railTests();
	sideHit(false, F(.95)); // midway between the side spheres
	for (int i = -22; i <= 22; ++i) {
		sideHit(false, i * F(.1));
		sideHit(true, i * F(.1));
	}
	// Front wheel already inside the bumper after a fast approach.
	Car bike = vehicle(true), car = vehicle(false);
	bike.pos[1] = -F(3.0);
	bike.move.y = F(.55);
	physPair(bike, car);
	assert(car.pos[1] - bike.pos[1] >= F(3.399));
	assert(bike.move.y < F(.05) && car.move.y > 0);

	// A car moving across the bike's side must push it clear.
	bike = vehicle(true);
	car = vehicle(false);
	car.pos[0] = F(1.05);
	car.move.x = -F(.35);
	physPair(car, bike);
	assert(car.pos[0] - bike.pos[0] >= F(1.299));
	assert(bike.move.x < 0 && car.move.x > -F(.35));

	// Keep accelerating into the same side gap for two seconds.
	bike = vehicle(true);
	car = vehicle(false);
	bike.right = {0, -ONE, 0};
	bike.fwd = {ONE, 0, 0};
	bike.pos[0] = -F(3);
	bike.pos[1] = F(.95);
	for (int i = 0; i < 120; ++i) {
		bike.move.x = F(.25);
		bike.pos[0] += fx::mul(bike.move.x, TS);
		car.pos[0] += fx::mul(car.move.x, TS);
		physPair(bike, car);
		assert(car.pos[0] - bike.pos[0] >= F(1.899));
	}

	// Rotate the car by 90 degrees and use a larger mountain bike wheel.
	bike = vehicle(true);
	car = vehicle(false);
	car.right = {0, ONE, 0};
	car.fwd = {-ONE, 0, 0};
	bike.wheelR[0] = F(.34);
	bike.pos[1] = -F(1.84);
	bike.pos[0] = F(.95);
	bike.move.y = F(.25);
	physPair(car, bike);
	assert(car.pos[1] - bike.pos[1] >= F(1.939));
	assert(bike.move.y < F(.05) && car.move.y > 0);

	// Clear passage alongside and above the car.
	bike = vehicle(true);
	car = vehicle(false);
	bike.pos[0] = F(1.4);
	bike.move.y = F(.3);
	physPair(bike, car);
	assert(bike.pos[0] == F(1.4) && bike.move.y == F(.3) && car.pos[0] == 0);
	bike.pos[0] = 0;
	bike.pos[2] = F(2);
	physPair(bike, car);
	assert(bike.pos[2] == F(2) && bike.move.y == F(.3) && car.pos[2] == 0);
	puts("BMX, car and train contact and clearance tests passed");
}
