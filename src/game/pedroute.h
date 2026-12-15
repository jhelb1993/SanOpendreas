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
	uint8_t count, retry;
	bool enabled, partial;
	float goalZ, radius;

	void begin(bool path, float z, float stop) {
		enabled = path;
		count = retry = 0;
		partial = false;
		goalZ = z;
		radius = stop;
	}

	bool plan(int start, int goal, bool allowPartial = false) {
		count = 0;
		partial = false;
		if (start == goal || (unsigned)start > 65535 || (unsigned)goal > 65535) return false;
		constexpr int limit = 64;
		alignas(4) uint16_t queue[limit];
		uint8_t parent[limit];
		queue[0] = start;
		int total = 1, best = 0;
		const auto* dest = allowPartial ? peddata::node(goal) : nullptr;
		const auto* first = peddata::node(start);
		if (!first) return false;
		auto distance = [&](const peddata::PathNode* n) {
			const float dx=peddata::nodeX(n)-peddata::nodeX(dest);
			const float dy=peddata::nodeY(n)-peddata::nodeY(dest);
			return dx*dx+dy*dy;
		};
		float closest = dest ? distance(first) : 0;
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
				if (id == goal) { best=total-1; break; }
				if (dest) {
					const float d=distance(next);
					if (d<closest) { closest=d; best=total-1; }
				}
			}
			if (queue[best]==goal) break;
		}
		if (!best || (queue[best]!=goal && total<limit)) return false;
		// Keep the first 24 nodes in reverse for O(1) consumption.
		int length=1;
		for (int at=best; at; at=parent[at]) ++length;
		if (length>24 && !allowPartial) return false;
		partial = queue[best]!=goal || length>24;
		for (int i=24; i<length; ++i) best=parent[best];
		for (int at=best;; at=parent[at]) {
			nodes[count++]=queue[at];
			if (!at) break;
		}
		return true;
	}

	// Direct tasks never look up nodes. Retry missing or evicted pages at
	// most twice per second, and continue long routes in bounded sections.
	bool steer(float x,float y,float z,float tx,float ty,bool flat,int ticks,float& dx,float& dy) {
		dx=tx-x; dy=ty-y;
		const float d2=dx*dx+dy*dy;
		if (d2<=radius*radius) return false;
		if (!enabled) return true;
		retry=retry>ticks ? retry-ticks : 0;
		if (!count && !retry) {
			const int from=peddata::nearestNode(x,y,z,15.f,flat);
			const int to=peddata::nearestNode(tx,ty,goalZ,15.f,flat);
			if (from>=0 && from==to) enabled=false;
			else if (!plan(from,to,true)) retry=30;
		}
		if (count) {
			if (!target(x,y,dx,dy) && !partial) enabled=false;
		}
		return true;
	}

	bool target(float x, float y, float& dx, float& dy) {
		while (count) {
			const auto* n = peddata::node(nodes[count - 1]);
			if (!n || (n->flags & peddata::PATHNODE_SWITCHED_OFF)) { count = 0; partial = true; break; }
			const float vx = peddata::nodeX(n) - x, vy = peddata::nodeY(n) - y;
			if (vx * vx + vy * vy > 0.75f * 0.75f) { dx = vx; dy = vy; return true; }
			--count;
		}
		return false;
	}
};

}
