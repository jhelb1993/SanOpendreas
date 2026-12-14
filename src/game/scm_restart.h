#pragma once

#include <stdint.h>

namespace scm {

// CRestart. Headings are converted to player radians when the VM reads them.
struct RestartPoint {
	float x, y, z, heading;
	float distance2(float px, float py) const {
		const float dx = x - px, dy = y - py;
		return dx * dx + dy * dy;
	}
};

struct Restarts {
	static constexpr int Capacity = 10;
	struct Stations {
		RestartPoint points[Capacity];
		uint8_t cities[Capacity], count;
		RestartPoint extra;
		float radius;

		void add(RestartPoint point, int unlocked) {
			if (unlocked < 0 || unlocked > 255) return;
			int i = 0;
			while (i < count && (points[i].x != point.x || points[i].y != point.y || points[i].z != point.z)) ++i;
			if (i == Capacity) return;
			if (i == count) ++count;
			points[i] = point;
			cities[i] = (uint8_t)unlocked;
		}
		const RestartPoint* nearest(float x, float y, int unlocked) const {
			if (radius > 0 && extra.distance2(x, y) <= radius * radius) return &extra;
			const RestartPoint* best = nullptr;
			float distance = 0;
			for (int i = 0; i < count; ++i) {
				if (cities[i] > unlocked) continue;
				const float d = points[i].distance2(x, y);
				if (!best || d < distance) { best = &points[i]; distance = d; }
			}
			return best;
		}
	};
	Stations hospital{}, police{};
	RestartPoint next{}, mission{};
	bool overrideNext = false, overrideMission = false;
	bool deathPenalties = true, arrestPenalties = true;
	bool freeHealthCare = false;

	int restartFine(bool arrested, int stars) {
		if (arrested) return arrestPenalties ? stars * 100 : 0;
		const bool charge = deathPenalties && !freeHealthCare;
		freeHealthCare = false;
		return charge ? 100 : 0;
	}

	bool choose(bool arrested, float x, float y, float heading, int cities, RestartPoint& result) {
		if (overrideNext) {
			result = next;
			overrideNext = false;
			return true;
		}
		if (overrideMission) {
			result = mission;
			result.heading = heading;
			return true;
		}
		const auto* point = (arrested ? police : hospital).nearest(x, y, cities);
		if (!point) return false;
		result = *point;
		return true;
	}
};

}
