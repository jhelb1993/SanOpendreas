#include "game/vehicledata.h"

namespace vehdata {

int findModel(int id) {
	// Stock vehicles.dveh is dense. Keep the scan for reordered/custom IDEs.
	const int n = count();
	if (id >= 400 && id - 400 < n && modelId(id - 400) == id) return id - 400;
	for (int i = 0; i < n; i++)
		if (modelId(i) == id) return i;
	return -1;
}

bool spawnable(int i) { return type(i) != VEH_UNKNOWN; }

bool enterable(int i) {
	const uint8_t t = type(i);
	return t != VEH_TRAILER && t != VEH_FHELI && t != VEH_FPLANE && t != VEH_UNKNOWN;
}

}
