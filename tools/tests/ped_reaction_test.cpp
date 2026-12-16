#include "game/ped_reaction.h"
#include "game/arrest.h"
#include "game/scm_pickups.h"
#include <cassert>
#include <cstdio>

int main() {
	using peds::fightChance;
	static_assert(peds::guardChance(90,20,false)>peds::guardChance(30,60,false));
	static_assert(peds::guardChance(30,60,true)<peds::guardChance(30,60,false));
	for (unsigned mask=0;mask<8;++mask) {
		assert(peds::scannerEnabled(mask,false,false)==!(mask&1));
		assert(peds::scannerEnabled(mask,true,false)==!(mask&2));
		assert(peds::scannerEnabled(mask,false,true)==!(mask&4));
		assert(peds::scannerEnabled(mask,true,true)==!(mask&2));
	}
	for (int dt=1;dt<=8;++dt) {
		float dive=0.f, step=0.f;
		for (int t=0;t<90;t+=dt) {
			dive+=peds::evadeStep(t,dt,true);
			step+=peds::evadeStep(t,dt,false);
		}
		assert(dive==2.f && step>1.5999f && step<1.6001f);
	}
	int hold=-1;
	assert(!peds::groundElapsed(hold,1000) && hold==-1);
	hold=48;
	assert(!peds::groundElapsed(hold,0) && hold==48);
	assert(!peds::groundElapsed(hold,47) && hold==1);
	assert(peds::groundElapsed(hold,4) && hold==0);
	assert(peds::groundElapsed(hold,0));
	using Pool = scm::Pickups;
	constexpr int street = fightChance(30, 45, false, false);
	static_assert(street > 0 && street < 100);
	static_assert(fightChance(70, 30, false, false) > street);
	static_assert(fightChance(30, 45, false, true) > street);
	static_assert(fightChance(30, 45, true, false) < street);
	static_assert(fightChance(0, 100, true, false) == 5);
	static_assert(fightChance(100, 0, false, true) == 95);

	// One officer must stay in reach for the whole arrest. A stopped
	// driver's timer cannot carry over to a knockdown after leaving.
	arrest::Hold officer{}, other{};
	assert(officer.inReach(false, 1.4f, 0.f, 0.f));
	assert(!officer.inReach(false, 1.6f, 0.f, 0.f));
	assert(!officer.inReach(false, 0.f, 0.f, -1.5f));
	assert(!officer.inReach(true, 0.f, 1.1f, 0.f));
	for (int i = 0; i < 29; ++i) assert(!officer.advance(true, 4));
	assert(!other.advance(true, 4));
	assert(officer.advance(true, 4));
	for (int i = 0; i < 29; ++i) assert(!officer.advance(true, 4));
	assert(!officer.advance(false, 1));
	for (int i = 0; i < 10; ++i) assert(!officer.advance(false, 4));
	officer = {}; // contact broken
	for (int i = 0; i < 11; ++i) assert(!officer.advance(false, 4));
	assert(officer.advance(false, 1));
	const float idle[] = {.001f, .001f, 0.f};
	const float sliding[] = {0.f, -.02f, 0.f};
	const float falling[] = {0.f, 0.f, .01f};
	assert(arrest::stopped(idle));
	assert(!arrest::stopped(sliding) && !arrest::stopped(falling));

	Pool pool{};
	constexpr uint32_t start = UINT32_MAX - 30;
	assert(!pool.streetDrop(1212, 0, 1, 2, 3, 0, start));
	assert(pool.streetDrop(1212, 31, 1, 2, 3, 0, start));
	assert(pool.streetDrop(346, 12, 2, 2, 3, 0, start));
	assert(pool.at(1, 2, 3, 0, true, 0) && !pool.at(1, 2, 3, 1, true, 0));
	const auto& cash = pool.extra[0];
	assert(cash.amount == 31 && !cash.available(start+44));
	assert(cash.available(start+45) && !cash.expired(start+2699));
	assert(cash.expired(start+2700) && !cash.available(start+2700));
	assert(pool.extra[1].model == 346 && pool.extra[1].amount == 12);
	for (int n = 2; n < 12; ++n) assert(pool.streetDrop(1212, 1, 0, 0, 0, 0, start));
	assert(!pool.streetDrop(1212, 1, 0, 0, 0, 0, start));
	pool.points[Pool::Stock].removed = true;
	assert(pool.deathDrop(346, 20, 0, 0, 0, 0) == Pool::Stock+1);
	assert(cash.deathDrop == Pool::Persistent && !cash.expired(start+3000));
	pool.reset();
	for (int n = 0; n < 24; ++n) assert(pool.create(Pool::Item, 0, 0, 0, 0));
	assert(!pool.streetDrop(1212, 1, 0, 0, 0, 0, start));
	for (int n = 0; n < 8; ++n) assert(pool.create(Pool::Item, 0, 0, 0, 0));
	puts("Ped reaction, arrest and street pickup checks passed");
}
