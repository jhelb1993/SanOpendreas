#pragma once

// CAmbienceTrackManager::UpdateAmbienceTrackAndVolume, excluding radio zones.
namespace audiozones {
inline int track(int zone) {
	switch (zone) {
	case 4: return 143;
	case 5:
	case 10:
		return zone == 5 ? 140 : 139;
	case 8: return 165;
	case 12: return 168;
	case 13: return 157;
	case 15: return 164;
	case 17: return 146;
	case 19: return 138;
	case 20: return 136;
	case 21: return 135;
	case 23: return 148;
	case 24: return 159;
	case 25: return 158;
	case 26: return 154;
	case 28:
	case 29: return 147;
	case 34: return 162;
	case 36: return 155;
	case 37: return 144;
	case 39: return 163;
	case 41: return 169;
	case 44: return 152;
	case 48: return 137;
	case 50: return 173;
	case 51: return 156;
	case 64: return 151;
	case 66: return 170;
	case 67: return 171;
	default: return -1;
	}
}
}
