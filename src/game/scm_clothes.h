#pragma once
#include <stdint.h>

namespace scm {

// CClothesDescription stores model and texture keys independently.
struct Clothes {
	struct Item { uint32_t texture, model; };
	Item parts[18]{};

	static uint32_t key(const char* s) {
		if (!s || !*s) return 0;
		uint32_t hash = 0xffffffffu;
		while (*s) {
			uint8_t c = *s++;
			if (c >= 'a' && c <= 'z') c -= 'a'-'A';
			hash ^= c;
			for (int bit = 0; bit < 8; ++bit) hash = (hash >> 1) ^ (0xedb88320u & -(hash & 1));
		}
		return hash;
	}
	void init(bool highFade) {
		*this = {};
		parts[0] = {key("vest"),key("vest")};
		parts[1] = {key(highFade ? "highfade" : "player_face"),key("head")};
		parts[2] = {key("jeansdenim"),key("jeans")};
		parts[3] = {key("sneakerbincblk"),key("sneaker")};
	}
};
}
