#pragma once
#include <stdint.h>

// SA GXT key hash: CRC32 table, init 0xFFFFFFFF, uppercased chars, no final xor.
inline uint32_t gxtKey(const char* s) {
	static uint32_t tab[256];
	if (!tab[1]) {
		for (uint32_t i = 0; i < 256; i++) {
			uint32_t c = i;
			for (int k = 0; k < 8; k++) c = c & 1 ? (c >> 1) ^ 0xEDB88320u : c >> 1;
			tab[i] = c;
		}
	}
	uint32_t key = 0xFFFFFFFFu;
	for (; *s; s++) {
		uint8_t c = (uint8_t)*s;
		if (c >= 'a' && c <= 'z') c -= 0x20;
		key = tab[(c ^ key) & 0xFF] ^ (key >> 8);
	}
	return key;
}
