#pragma once
#include <stdint.h>

namespace contacts {
// CPhysical::AddCollisionRecord, indexed by resident pool slot. Keep all
// substeps until every script thread has seen the same set of contacts.
constexpr int Player = 0, Peds = 12, Cars = 8, Bodies = 1 + Peds + Cars;
constexpr int ped(int id) { return unsigned(id) < Peds ? id + 1 : -1; }
constexpr int car(int id) { return unsigned(id) < Cars ? id + 1 + Peds : -1; }

struct Log {
	uint32_t pairs[Bodies];
	uint16_t props[Bodies];
	void record(int a, int b) {
		if (unsigned(a) >= Bodies || unsigned(b) >= Bodies || a == b) return;
		pairs[a] |= 1u << b;
		pairs[b] |= 1u << a;
	}
	bool hit(int a, int b) const {
		return unsigned(a) < Bodies && unsigned(b) < Bodies && (pairs[a] & (1u << b));
	}
	void forget(int a) {
		if (unsigned(a) >= Bodies) return;
		for (uint32_t bits = pairs[a]; bits; bits &= bits - 1)
			pairs[__builtin_ctz(bits)] &= ~(1u << a);
		pairs[a] = props[a] = 0;
	}
	static constexpr unsigned bit(int h) { return h > 0 && h <= 16 ? 1u << (h-1) : 0; }
	void object(int a, int h) {
		if (unsigned(a) < Bodies) props[a] |= bit(h);
	}
	bool hitObject(int a, int h) const {
		return unsigned(a) < Bodies && (props[a] & bit(h));
	}
	void forgetObject(int h) {
		for (auto& mask : props) mask &= ~bit(h);
	}
};
inline Log recent{};
} // namespace contacts
