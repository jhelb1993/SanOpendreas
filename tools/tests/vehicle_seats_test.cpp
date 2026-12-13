// g++ -std=c++17 -O2 -Wall -Wextra -I. -Isrc tools/tests/vehicle_seats_test.cpp -o /tmp/vehicle-seats-test
#include "game/vehiclemodel.h"

#include <cassert>
#include <cstdio>

int main() {
	using namespace vehmdl;
	Model m{};
	float point[3];
	// The BMX front dummy is slightly off centre in the converted model.
	m.seat[0] = 47.f / 4096;
	assert(passengerCount(m) == 0);
	assert(choosePassengerSeat(m, -1, 0) == -1);
	assert(!passengerPosition(m, 0, point));

	// A motorcycle has one seat behind the driver.
	m.hasRearSeat = true;
	m.rearSeat[1] = -0.75f;
	assert(passengerCount(m) == 1);
	assert(passengerPosition(m, 0, point) && point[1] == -0.75f);
	assert(!passengerPosition(m, 1, point));

	// Picador and Greenwood seat coordinates from their DMDL frames.
	m.hasRearSeat = false;
	m.seat[0] = -2134.f / 4096;
	m.seat[1] = 248.f / 4096;
	m.seat[2] = -416.f / 4096;
	assert(choosePassengerSeat(m, -1, 0) == 0);
	assert(choosePassengerSeat(m, -1, 1) == -1);
	assert(choosePassengerSeat(m, 1, 0) == -1);
	assert(passengerPosition(m, 0, point));
	assert(point[0] == -m.seat[0] && point[1] == m.seat[1] && point[2] == m.seat[2]);

	m.hasRearSeat = true;
	m.rearSeat[0] = 1892.f / 4096;
	m.rearSeat[1] = -3717.f / 4096;
	m.rearSeat[2] = -397.f / 4096;
	assert(passengerCount(m) == 3);
	assert(choosePassengerSeat(m, -1, 1) == 1);
	assert(choosePassengerSeat(m, -1, 3) == 2);
	assert(choosePassengerSeat(m, -1, 7) == -1);
	assert(choosePassengerSeat(m, 1, 2) == -1);
	assert(choosePassengerSeat(m, 2, 0) == 2);
	assert(!passengerPosition(m, -1, point) && !passengerPosition(m, 3, point));
	for (int i = 1; i <= 2; ++i) {
		assert(passengerPosition(m, i, point));
		assert(point[0] == (i == 1 ? -m.rearSeat[0] : m.rearSeat[0]));
		assert(point[1] == m.rearSeat[1] && point[2] == m.rearSeat[2]);
	}
	puts("Passenger seat selection and positions passed");
}
