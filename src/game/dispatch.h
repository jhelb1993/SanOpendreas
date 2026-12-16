#pragma once
#include <stdint.h>

namespace veh {

// Active simulation ticks, independent of rendered frames and menus.
struct Dispatch {
	static constexpr unsigned Police = 6*60, Backup = 3*60, Air = 12*60;
	static constexpr unsigned Fire = 8*60, Medical = 10*60;
	uint16_t ground = 0, air = 0;
	uint32_t now = 0, reported = 0;
	int incident = 0; // vehicle slot + 1, or -(ped slot + 1)

	static uint16_t advance(unsigned elapsed, unsigned ticks, unsigned limit) {
		return ticks >= limit-elapsed ? limit : elapsed+ticks;
	}
	void update(unsigned ticks, bool pursuit, bool helicopter) {
		now += ticks;
		ground = pursuit ? advance(ground,ticks,Police+3*Backup) : 0;
		air = pursuit && helicopter ? advance(air,ticks,Air) : 0;
	}
	bool patrol(int active) const { return ground >= Police + active*Backup; }
	bool flight() const { return air >= Air; }
	bool ready(int slot) {
		if (slot != incident) {
			incident = slot;
			reported = now;
		}
		return slot && now-reported >= (slot>0 ? Fire : Medical);
	}
};
}
