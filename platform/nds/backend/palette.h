#pragma once

#include <stdint.h>

extern "C" void opaquePaletteBlocks(uint16_t* dst, const uint16_t* src, unsigned blocks);

namespace tex {

// DTEX stores RGB555. Set bit 15 for each real colour before libnds
// uploads the palette. Padding is kept transparent by the caller.
inline void opaquePalette(uint16_t* dst, const uint16_t* src, unsigned count) {
#if defined(ARM9) && !defined(__thumb__)
	if (count >= 8 && !((uintptr_t(src) | uintptr_t(dst)) & 3)) {
		const unsigned blocks = count / 8;
		opaquePaletteBlocks(dst, src, blocks);
		src += blocks * 8;
		dst += blocks * 8;
		count &= 7;
	}
#endif
	for (unsigned i = 0; i < count; ++i) dst[i] = src[i] | 0x8000;
}

}
