#pragma once

#include <stdint.h>

// Each table has 12x12 pointers to RGB15 tiles (or null for sea).
// The pixel array must be the first member of each tile.
extern "C" {
void radarRow32(uint16_t* dst, int count, int u, int v, int du, int dv, const void* tiles, unsigned sea);
void radarRow64(uint16_t* dst, int count, int u, int v, int du, int dv, const void* tiles, unsigned sea);
}

struct RadarMarch {
	int x, y, step, cosine, sine, texels;
	int du, dv;
	const void* tiles;
	unsigned sea;
	decltype(&radarRow32) row;
};
extern "C" void radarDisc(uint16_t* top, const uint8_t* half, const RadarMarch*, int radius);
extern "C" int radarSkipPoints(const void*, int count, const int* circle);
extern "C" uint64_t radarPoint(const int* transform, int x, int y);
