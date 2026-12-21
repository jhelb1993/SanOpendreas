#pragma once

#include "game/scm_inventory.h"
#include <math.h>

namespace scm::player_rules {

// Keep ADD_SCORE within the signed HUD range even for extreme script deltas.
inline int moneyAfter(int current, int delta) {
    const int64_t sum = int64_t(current) + delta;
    return sum > 99999999 ? 99999999 : sum < -9999999 ? -9999999 : int(sum);
}

inline int points(float value) {
    if (isnan(value)) return 0;
    if (value >= float(INT32_MAX)) return INT32_MAX;
    if (value <= float(INT32_MIN)) return INT32_MIN;
    return int(value);
}

template<class Player>
inline void increaseLimit(Player& player, bool armour, int amount) {
    float& limit = armour ? player.maxArmour : player.maxHealth;
    limit = fmaxf(armour ? 0.f : 1.f, limit + amount);
    (armour ? player.armour : player.health) = limit;
}

inline bool applyWanted(int current, int requested, bool noDrop) {
    return !noDrop || requested > current;
}

// Leave model updates and parked weapons to the owning host.
inline bool selectWeapon(Inventory& inventory, int type) {
    if (!inventory.has(type)) return false;
    inventory.selected = type;
    return true;
}

} // namespace scm::player_rules
