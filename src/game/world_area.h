#pragma once

namespace world {

// CEntity::IsInCurrentArea. Area 13 is shared scenery and entities.
// Negative values can hide a pooled actor without destroying its handle.
constexpr bool validArea(int area) { return unsigned(area) <= 18; }
constexpr bool visibleInArea(int assigned, int current) {
	return assigned == 13 || (assigned == current && assigned >= 0);
}
constexpr bool shareArea(int a, int b) {
	return validArea(a) && validArea(b) && (a == b || a == 13 || b == 13);
}

} // namespace world
