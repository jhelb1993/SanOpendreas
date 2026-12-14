#pragma once
#include <stdint.h>

namespace player {

// CStats counters in 60 Hz game ticks. Also stored verbatim in GMIS v8.
struct Fitness {
	enum Activity { Run, Sprint, Cycle, Swim };
	float stamina = 100;
	uint16_t healthStat = 569, hoursHungry = 0;
	uint16_t training = 0, conditioning = 0, ticks[4] = {};

	static int hp(int stat) { return (stat * 100 + 284) / 569; }
	void setHealthStat(int value, float& maximum, float& health) {
		value = value < 569 ? 569 : value > 1000 ? 1000 : value;
		// Keep independent mission upgrades and any existing damage.
		const int delta = hp(value) - hp(healthStat);
		healthStat = value;
		maximum += delta;
		if (maximum < 1) maximum = 1;
		if (health > 0) {
			health += delta;
			if (health < 1) health = 1;
			if (health > maximum) health = maximum;
		}
	}

	bool train(Activity activity, unsigned elapsed, float& maximum, float& health) {
		// ar_stats.dat stamina and max health intervals.
		const unsigned period = (activity == Swim ? 180 : 300) * 60;
		auto& time = ticks[activity];
		time += elapsed;
		if (time >= period) {
			time -= period;
			stamina += activity == Run ? 5 : activity == Sprint ? 10 : 50;
			if (stamina > 1000) stamina = 1000;
		}
		training += elapsed;
		if (training >= 600 * 60) {
			training -= 600 * 60;
			setHealthStat(healthStat + 20, maximum, health);
		}
		// DS approximation of energy expenditure, in running-equivalent ticks.
		conditioning += elapsed * (activity == Sprint ? 3 : activity == Swim ? 2 : 1);
		if (conditioning < 300 * 60) return false;
		conditioning -= 300 * 60;
		return true;
	}
};
}
