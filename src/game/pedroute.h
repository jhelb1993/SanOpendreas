#pragma once

#include "game/peddata.h"

namespace pedroute {

#ifdef ARM9
extern "C" bool pedRouteSeen(const uint16_t* queue, unsigned count, unsigned id);
#endif

// CTaskComplexFollowNodeRoute, restricted to the resident pedestrian graph.
// Keep node IDs, never pointers into pages that can be evicted between steps.
struct Route {
	uint16_t nodes[24];
	uint8_t count;

	bool plan(int start, int goal) {
		count = 0;
		if (start == goal || (unsigned)start > 65535 || (unsigned)goal > 65535) return false;
		constexpr int limit = 64;
		alignas(4) uint16_t queue[limit];
		uint8_t parent[limit];
		queue[0] = start;
		int total = 1;
		for (int i = 0; i < total && total < limit; ++i) {
			const auto* n = peddata::node(queue[i]);
			if (!n || (n->flags & peddata::PATHNODE_SWITCHED_OFF)) continue;
			for (int k = 0; k < n->numLinks && total < limit; ++k) {
				const int id = peddata::link(n, k);
				if ((unsigned)id > 65535) continue;
#ifdef ARM9
				if (pedRouteSeen(queue, total, id)) continue;
#else
				int j = 0;
				while (j < total && queue[j] != id) ++j;
				if (j != total) continue;
#endif
				const auto* next = peddata::node(id);
				if (!next || (next->flags & peddata::PATHNODE_SWITCHED_OFF)) continue;
				parent[total] = i;
				queue[total++] = id;
				if (id != goal) continue;
				// Reverse order allows O(1) consumption from the end.
				for (int at = total - 1;; at = parent[at]) {
					if (count == 24) { count = 0; return false; }
					nodes[count++] = queue[at];
					if (!at) return true;
				}
			}
		}
		return false;
	}

	bool target(float x, float y, float& dx, float& dy) {
		while (count) {
			const auto* n = peddata::node(nodes[count - 1]);
			if (!n || (n->flags & peddata::PATHNODE_SWITCHED_OFF)) { count = 0; break; }
			const float vx = peddata::nodeX(n) - x, vy = peddata::nodeY(n) - y;
			if (vx * vx + vy * vy > 0.75f * 0.75f) { dx = vx; dy = vy; return true; }
			--count;
		}
		return false;
	}
};

}
