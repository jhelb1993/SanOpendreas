#pragma once

namespace peds {

// Reduced CEventDamage decision for ordinary pedestrians. Keep the response
// to a combo stable while the same attacker is still the target.
constexpr int fightChance(int temper, int fear, bool hurt, bool cornered) {
	const int chance = 50 + temper - fear - (hurt ? 30 : 0) + (cornered ? 20 : 0);
	return chance < 5 ? 5 : chance > 95 ? 95 : chance;
}

}
