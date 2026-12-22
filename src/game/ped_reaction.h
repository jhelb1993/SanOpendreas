#pragma once
#include <stdint.h>

namespace peds {

// CPedIntelligence constructor and CEventGunShot::AffectsPed.
// 098A overrides mission perception even outside an active riot.
constexpr float perceptionRange(bool gang) { return gang ? 40.f : 15.f; }
constexpr float gunshotRange(bool mission, float perception, float overrideRange) {
	return !mission ? 45.f : overrideRange>0.f ? overrideRange : perception;
}

// CEventHandler. Keep a short priority window for transients. A continuing
// reaction remains queryable after the window but can then be interrupted.
struct PedEvent {
	uint8_t id, ticks, task;
	static constexpr int priority(int e) {
		switch (e) {
		// CEvent subclasses' GetEventPriority. Source-specific overrides
		// require more context than this compact event record carries.
		case 1: return 58;  // vehicle collision
		case 2: return 60;  // pedestrian collision
		case 7: return 40;  // dragged out of a car
		case 8: return 70;  // knocked off a bike
		case 9: return 65;  // damage
		case 10: return 73; // death
		case 11: return 15; // dead pedestrian
		case 12: return 51; // potential run-over
		case 14: return 14; // hit and run
		case 15: return 35; // gunshot
		case 30: return 19; // vehicle threat
		case 31: return 50; // gun aimed at pedestrian
		case 36: return 26; // acquaintance hate
		case 37: return 24; // dislike
		case 38: return 22; // like
		case 39: return 23; // respect
		case 49: return 36; // bullet passing nearby
		case 56: return 29; // potential walk into vehicle
		case 79: return 54; // vehicle on fire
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


// 0688 uses the current activity, not the origin of the actor.
constexpr bool scannerEnabled(unsigned blocked, bool seated, bool scripted) {
	return !(blocked & (seated ? 2u : scripted ? 4u : 1u));
}

constexpr int guardChance(int temper, int fear, bool hurt) {
	const int chance=18+(temper-fear)/3-(hurt ? 12 : 0);
	return chance<4 ? 4 : chance>40 ? 40 : chance;
}

// EV_step travels backwards in the PC clip. Both DS evasions use the
// selected escape direction, including when streaming cannot supply root keys.
inline float evadeStep(int elapsed, int dt, bool dive) {
	const int duration=dive ? 32 : 20;
	if (elapsed>=duration) return 0.f;
	const int count=dt>duration-elapsed ? duration-elapsed : dt;
	return count*(dive ? .0625f : .08f);
}

// A negative duration holds until an explicit task cancellation.
template<class T> inline bool groundElapsed(T& ticks, int dt) {
	if (ticks<0) return false;
	ticks=ticks>dt ? ticks-dt : 0;
	return ticks==0;
}

// Reduced CEventDamage decision for ordinary pedestrians. Keep the response
// to a combo stable while the same attacker is still the target.
constexpr int temperament(int temper,int fear) {
    const int chance=50+temper-fear;
    return chance<0 ? 0 : chance>100 ? 100 : chance;
}
constexpr bool fightsBack(int chance,unsigned roll) { return int(roll%100)<chance; }

constexpr int fightChance(int temper, int fear, bool hurt, bool cornered) {
	const int chance = temperament(temper,fear) - (hurt ? 30 : 0) + (cornered ? 20 : 0);
	return chance < 5 ? 5 : chance > 95 ? 95 : chance;
}

}
