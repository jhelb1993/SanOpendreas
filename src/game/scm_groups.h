#pragma once

#include <stdint.h>

namespace scm {

// CPedAcquaintance. A zero nibble inherits the type default. Explicit neutral
// overrides let CLEAR_RELATIONSHIP suppress an existing default.
struct Attitudes {
	enum : int { Respect, Like, Ignore, Dislike, Hate, Neutral, Inherit = -1 };
	uint8_t pairs[16];

	int get(int type) const {
		if ((unsigned)type >= 32) return Inherit;
		return ((pairs[type / 2] >> ((type & 1) * 4)) & 15) - 1;
	}
	void set(int type, int value) {
		if ((unsigned)type >= 32 || value < Inherit || value > Neutral) return;
		const int shift = (type & 1) * 4;
		auto& pair = pairs[type / 2];
		pair = (pair & ~(15 << shift)) | ((value + 1) << shift);
	}
};

struct Relationships {
	Attitudes types[32]{};

	int get(int from, int to) const {
		if ((unsigned)from >= 32 || (unsigned)to >= 32) return Attitudes::Neutral;
		const int value = types[from].get(to);
		if (value != Attitudes::Inherit) return value;
		// MAIN 0xdb5d..0xdbdc (0746) overrides ped.dat before INTRO.
		// Dislike alone does not trigger CEventAcquaintancePedHate.
		constexpr int Ballas = 7, Grove = 8, Vagos = 9, Aztecas = 14;
		const auto local = [](int type) { return (type >= Ballas && type <= Vagos) || type == Aztecas; };
		if (from >= 7 && from <= 16) {
			if (!to && local(from)) return from == Grove ? Attitudes::Like : Attitudes::Dislike;
			if (to >= 7 && to <= 16) {
				if (from == to) return Attitudes::Respect;
				if (local(from) && local(to) && (from <= Grove) != (to <= Grove)) return Attitudes::Dislike;
				return Attitudes::Hate;
			}
		}
		if ((from == 4 || from == 5) && (to == 4 || to == 5)) return Attitudes::Respect;
		if (from == 6 && (to == 17 || to == 20)) return Attitudes::Hate;
		if ((from == 20 || from == 22) && to == 6) return Attitudes::Hate;
		if ((from == 6 || from == 18 || from == 19) && (to == 6 || to == 18 || to == 19) &&
		    (from != to || from == 6)) return Attitudes::Respect;
		return Attitudes::Neutral;
	}
	// A per-ped override is directional. Clearing a matching inherited value
	// must suppress the default without modifying the rest of the ped type.
	bool changeActor(Attitudes& actor, int from, int to, int value, bool clear) const {
		if ((unsigned)value > Attitudes::Hate || ((unsigned)to >= 32 && !(clear && to == -1))) return false;
		bool changed = false;
		for (int i = to < 0 ? 0 : to; i < (to < 0 ? 32 : to + 1); ++i) {
			const int local = actor.get(i);
			const int current = local == Attitudes::Inherit ? get(from, i) : local;
			if (clear && current != value) continue;
			actor.set(i, clear ? Attitudes::Neutral : value);
			changed |= clear || current != value;
		}
		return changed;
	}
	void change(int from, int to, int value, bool clear) {
		if ((unsigned)from >= 32 || (unsigned)value > Attitudes::Hate) return;
		if (!clear || get(from, to) == value)
			types[from].set(to, clear ? Attitudes::Neutral : value);
	}
};

// CPedGroupMembership. Handle zero is the player's persistent group.
// Keep vacant slots stable for GET_GROUP_MEMBER.
struct Groups {
	static constexpr int Count = 4, Capacity = 7;
	struct Group {
		bool used, noBoarding;
		int leader, members[Capacity];
		float separation;
		int decision = 0, allocator = 0;
		int slot(int actor) const {
			if (actor > 0)
				for (int i = 0; i < Capacity; ++i) if (members[i] == actor) return i;
			return -1;
		}
		int size() const {
			int n = 0;
			for (int member : members) n += member != 0;
			return n;
		}
	};
	Group entries[Count] = {{true, false, 1, {}, 0}};
	bool recruitment = true;
	enum Order { Manual, Always, Never };
	Order order = Manual;
	bool waiting = false;
	void force(Order mode, bool enabled) {
		if (enabled) {
			order = mode;
			waiting = mode == Never;
		} else if (order == mode) {
			order = Manual;
			waiting = false;
		}
	}
	bool toggleWait() {
		if (order != Manual || !entries[0].size()) return false;
		waiting = !waiting;
		return true;
	}
	bool shouldWait(bool ignoresOrders) const {
		return order == Never || (order == Manual && waiting && !ignoresOrders);
	}
	int limit = Capacity;

	// CStats::FindMaxNumberOfGroupMembers skips a one-member tier.
	int recruitLimit(float respect) const {
		if (!(respect >= 10)) return 0;
		const int tier = 2 + (respect >= 60) + (respect >= 160) +
		                 (respect >= 330) + (respect >= 540) + (respect >= 800);
		return tier < limit ? tier : limit;
	}

	Group* find(int id) {
		return (unsigned)id < Count && entries[id].used ? &entries[id] : nullptr;
	}
	int create() {
		for (int i = 1; i < Count; ++i)
			if (!entries[i].used) { entries[i].used = true; return i; }
		return -1;
	}
	void detach(int actor) {
		if (actor <= 1) return;
		for (auto& group : entries) {
			if (group.leader == actor) group.leader = 0;
			for (int& member : group.members) if (member == actor) {
				member = 0;
				if (&group == entries && order == Manual && !group.size()) waiting = false;
			}
		}
	}
	bool assign(int id, int actor, bool leader) {
		auto* g = find(id);
		if (!g || actor <= 1 || (!id && leader)) return false;
		if (leader) {
			detach(actor);
			g->leader = actor;
			return true;
		}
		if (g->slot(actor) >= 0) return true;
		for (int& member : g->members) {
			if (member) continue;
			detach(actor);
			member = actor;
			return true;
		}
		return false;
	}
};

}
