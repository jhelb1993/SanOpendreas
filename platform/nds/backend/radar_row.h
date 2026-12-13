#pragma once

#include <stdint.h>

// Each table has 12x12 pointers to RGB15 tiles (or null for sea).
// The pixel array must be the first member of each tile.
extern "C" {
void radarRow32(uint16_t* dst, int count, int u, int v, int du, int dv, const void* tiles, unsigned sea);
void radarRow64(uint16_t* dst, int count, int u, int v, int du, int dv, const void* tiles, unsigned sea);
}
