#pragma once
#include <stdint.h>

namespace peddata {
// CPopCycle changes the day table at 20:00 on Friday and Sunday.
inline bool weekend(int day,int hour) {
    return day==7 || day==0 || (day==1 && hour<20) || (day==6 && hour>=20);
}

inline int pedGroupOf(int group, int worldZone) {
	// ePopcycleGroup -> first ePopcyclePedGroup; LA/SF/VG variants are adjacent.
	static const uint8_t base[18] = { 0, 3, 6, 9, 10, 11, 14, 17, 20, 23, 26, 29, 30, 33, 36, 39, 40, 41 };
	static const uint8_t triple[18] = { 1, 1, 1, 0, 0, 1, 1, 1, 1, 1, 1, 0, 1, 1, 1, 0, 0, 0 };
	if (worldZone < 0 || worldZone > 2) worldZone = 0;
	if (group >= 0 && group < 18) return base[group] + (triple[group] ? worldZone : 0);
	if (group >= 18 && group < 33) return group + 24;
	return -1;
}

}
