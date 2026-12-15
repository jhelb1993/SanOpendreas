#pragma once

#include <stdint.h>
#include <string.h>

namespace scm {

// CPickups. Stock IDs are stable across saves, temporary handles follow them.
struct Pickups {
	enum Kind : uint8_t { Empty, Item, Cash, Income, Locked, Sale, Horseshoe, Snapshot, Oyster };
	static constexpr int PerSet = 50, Properties = 32, Stock = 3 * PerSet + Properties;
	static constexpr int Capacity = Stock + 32, SaveBytes = (Stock + 7) / 8;
	struct Point {
		float x, y, z;
		Kind kind;
		bool collected, removed;
		uint8_t area;
		bool live() const { return kind != Empty && !removed && !collected; }
		bool near(float px, float py, float pz, float radius) const {
			const float dx = x-px, dy = y-py, dz = z-pz;
			return dx*dx + dy*dy <= radius*radius && dz >= -2.2f && dz <= 2.2f;
		}
	};
	enum Drop : uint8_t { None, Persistent, Temporary };
	struct Extra {
		int model, type, amount, rate, limit;
		uint32_t minute;
		union { uint32_t fraction, droppedAt; };
		char key[9];
		bool notified, inside;
		Drop deathDrop;
		bool expired(uint32_t vb) const { return deathDrop == Temporary && vb - droppedAt >= 60 * 45; }
		bool available(uint32_t vb) const { return deathDrop != Temporary || (vb - droppedAt >= 45 && !expired(vb)); }
	};
	Point points[Capacity]{};
	Extra extra[Capacity-Stock]{};
	int prices[Properties]{};
	bool indexed = false;
	uint32_t revision = 0;

	Point* get(int h) {
		if (h <= 0 || h > Capacity) return nullptr;
		auto& p = points[h-1];
		return p.kind != Empty && !p.removed ? &p : nullptr;
	}
	void reset() {
		++revision;
		for (int i = 0; i < Capacity; ++i) {
			if (i < Stock && indexed) points[i].collected = points[i].removed = false;
			else points[i] = {};
		}
	}
	void save(uint8_t (&bits)[SaveBytes]) const {
		memset(bits, 0, sizeof bits);
		for (int i = 0; i < Stock; ++i) if (indexed && points[i].collected) bits[i/8] |= 1u << (i%8);
	}
	void restore(const uint8_t (&bits)[SaveBytes]) {
		reset();
		for (int i = 0; i < Stock; ++i) points[i].collected = indexed && (bits[i/8] & (1u << (i%8)));
	}
	int create(Kind kind, float x, float y, float z, int area, int amount = 0, const char* key = "") {
		++revision;
		if ((kind >= Horseshoe || (indexed && kind >= Locked)) && !area) {
			const int start = kind >= Horseshoe ? (kind-Horseshoe)*PerSet : 3*PerSet;
			const int end = start < 3*PerSet ? start + PerSet : Stock;
			for (int i = start; i < end; ++i) {
				auto& p = points[i];
				if (p.kind != Empty && (p.x != x || p.y != y || p.z != z)) continue;
				if (p.kind == Empty) p = {x,y,z,kind,false,false,0};
				if (start == 3*PerSet && (kind != p.kind || amount != prices[i-start] ||
				    strcmp(key, kind == Sale ? "PROP_3" : "PROP_4"))) break;
				p.removed = false;
				return i+1;
			}
		}
		for (int i = Stock; i < Capacity; ++i) {
			if (points[i].kind != Empty && !points[i].removed) continue;
			points[i] = {x,y,z,kind,false,false,(uint8_t)area};
			auto& e = extra[i-Stock];
			e = {};
			e.amount = amount;
			for (int k = 0; k < 8 && key[k]; ++k) e.key[k] = key[k];
			return i+1;
		}
		return 0;
	}
	int deathDrop(int model,int amount,float x,float y,float z,int area) {
		const int h=create(Item,x,y,z,area,amount);
		if (h) {
			auto& e=extra[h-1-Stock];
			e.model=model;
			e.deathDrop=Persistent;
		}
		return h;
	}
	// CPed::CreateDeadPedMoney / CreateDeadPedWeaponPickups. Keep at least
	// eight temporary handles available to scripts even in a crowded street.
	bool streetDrop(int model, int amount, float x, float y, float z, int area, uint32_t vb) {
		if (amount <= 0 || model <= 0) return false;
		int free = 0, drops = 0;
		for (int i = Stock; i < Capacity; ++i) {
			if (points[i].kind == Empty || points[i].removed) ++free;
			else if (extra[i-Stock].deathDrop == Temporary) ++drops;
		}
		if (free <= 8 || drops >= 12) return false;
		const int h = deathDrop(model, amount, x, y, z, area);
		if (!h) return false;
		auto& e = extra[h-1-Stock];
		e.deathDrop = Temporary;
		e.droppedAt = vb;
		return true;
	}
	int price(int i) const { return i < Stock ? prices[i-3*PerSet] : extra[i-Stock].amount; }
	bool buy(int i, int& money) {
		auto& p = points[i];
		if (!p.live() || p.kind != Sale || price(i) < 0 || money < price(i)) return false;
		money -= price(i);
		p.collected = true;
		return true;
	}
	void accrue(int i, uint32_t now) {
		auto& e = extra[i-Stock];
		const uint32_t elapsed = now - e.minute;
		if (!elapsed) return;
		e.minute = now;
		if (e.rate <= 0 || e.amount >= e.limit) return;
		const uint64_t units = (uint64_t)elapsed * e.rate + e.fraction;
		const uint64_t gain = units / 1440;
		if (gain >= (uint32_t)(e.limit-e.amount)) { e.amount = e.limit; e.fraction = 0; }
		else { e.amount += (int)gain; e.fraction = units % 1440; }
	}
	bool at(float x, float y, float z, int area, bool cash, uint32_t now) {
		for (int i = 0; i < Capacity; ++i) {
			auto& p = points[i];
			if (!p.live() || p.area != area || !p.near(x,y,z,1.6f)) continue;
			if (p.kind == Income) {
				accrue(i, now);
				if (!extra[i-Stock].amount) continue;
			}
			if (cash && p.kind != Cash && p.kind != Income && !(p.kind == Item && extra[i-Stock].model == 1212)) continue;
			if (p.kind != Locked) return true;
		}
		return false;
	}
};
}
