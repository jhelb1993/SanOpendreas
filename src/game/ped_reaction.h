#pragma once
#include <stdint.h>

namespace peds {

// CEventHandler. Keep a short priority window for transients. A continuing
// reaction remains queryable after the window but can then be interrupted.
struct PedEvent {
	uint8_t id, ticks, task;
	static constexpr int priority(int e) {
		switch (e) {
		case 7: case 9: return 6;   // damage
		case 12: return 5;  // imminent collision
		case 31: case 49: return 4;  // direct threat
		case 15: return 3;  // nearby shot
		case 11: return 2;  // death
		default: return 1;
		}
	}
	bool blocks(int e) const { return ticks && priority(id)>priority(e); }
	void begin(int e, uint8_t reaction=0) {
		id=e;
		ticks=e==9 ? 60 : e==12 ? 45 : 30;
		task=reaction;
	}
	void advance(int dt) { ticks=dt>=ticks ? 0 : ticks-dt; }
	int current(int active) const { return ticks || (task && active==task) ? id : -1; }
};


// Reduced CEventDamage decision for ordinary pedestrians. Keep the response
// to a combo stable while the same attacker is still the target.
constexpr int fightChance(int temper, int fear, bool hurt, bool cornered) {
	const int chance = 50 + temper - fear - (hurt ? 30 : 0) + (cornered ? 20 : 0);
	return chance < 5 ? 5 : chance > 95 ? 95 : chance;
}

}
