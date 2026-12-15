#pragma once

#include <math.h>
#include "game/ped_types.h"

namespace veh {

// Path cells are paged. Keep coordinates rather than pointers into the graph.
struct TrafficRoute {
	// One path quantisation step below the pavement on typical city roads.
	static constexpr float surfaceOffset = .125f;
	int16_t ax, ay, bx, by, nx, ny;
	bool valid, hasNext, bend;
	float length, laneX, laneY, targetX, targetY, corner, offsetX, offsetY;

	bool segment(const peddata::PathNode& a, const peddata::PathNode& b) {
		if (valid && ax == a.x && ay == a.y && bx == b.x && by == b.y) return true;
		valid = hasNext = false;
		ax = a.x; ay = a.y; bx = b.x; by = b.y;
		const float sx = (bx - ax) * 0.125f, sy = (by - ay) * 0.125f;
		length = sqrtf(sx * sx + sy * sy);
		if (length < 1.0f) return false;
		laneX = sy * 1.35f / length;
		laneY = -sx * 1.35f / length;
		targetX = bx * 0.125f + laneX;
		targetY = by * 0.125f + laneY;
		valid = true;
		return true;
	}

	// Project onto the centreline so lane offsets don't change elevation.
	float height(const peddata::PathNode& a, const peddata::PathNode& b, float x, float y) const {
		if (!valid || a.z == b.z) return a.z * .125f;
		const float along = (x - ax * .125f) * (bx - ax) + (y - ay * .125f) * (by - ay);
		const float t = along * .125f / (length * length);
		return (a.z + (b.z - a.z) * (t < 0.f ? 0.f : t > 1.f ? 1.f : t)) * .125f;
	}

	float lookAhead(const peddata::PathNode* next, float distance2, float& tx, float& ty) {
		if (!next) return 0.0f;
		if (!hasNext || nx != next->x || ny != next->y) {
			nx = next->x; ny = next->y;
			hasNext = true;
			const float dx = (nx - bx) * 0.125f, dy = (ny - by) * 0.125f;
			const float nl = sqrtf(dx * dx + dy * dy);
			bend = nl > 1.0f;
			if (bend) {
				const float sx = (bx - ax) * 0.125f, sy = (by - ay) * 0.125f;
				const float turn = 1.0f - (sx * dx + sy * dy) / (length * nl);
				corner = turn < 0.0f ? 0.0f : turn > 2.0f ? 2.0f : turn;
				offsetX = (dx * 4.0f + dy * 1.35f) / nl - laneX;
				offsetY = (dy * 4.0f - dx * 1.35f) / nl - laneY;
			}
		}
		if (!bend) return 0.0f;
		// Caller advances the route below 3 m. Beyond 12 m the blend is zero.
		if (distance2 < 144.0f) {
			const float blend = (12.0f - sqrtf(distance2)) / 9.0f;
			tx += offsetX * blend;
			ty += offsetY * blend;
		}
		return corner;
	}
};

}
