#pragma once

#include <stdint.h>

namespace tex {

// DTEX stores RGB555. Set bit 15 for each real colour before libnds
// uploads the palette. Padding is kept transparent by the caller.
inline void opaquePalette(uint16_t* dst, const uint16_t* src, unsigned count) {
#if defined(ARM9) && !defined(__thumb__)
	if (count >= 8 && !((uintptr_t(src) | uintptr_t(dst)) & 3)) {
		unsigned blocks = count / 8;
		const uint32_t mask = 0x80008000u;
		asm volatile(
			"1: ldmia %[src]!, {r4-r7}\n\t"
			"subs %[blocks], %[blocks], #1\n\t"
			"orr r4, r4, %[mask]\n\t"
			"orr r5, r5, %[mask]\n\t"
			"orr r6, r6, %[mask]\n\t"
			"orr r7, r7, %[mask]\n\t"
			"stmia %[dst]!, {r4-r7}\n\t"
			"bne 1b"
			: [src] "+&r"(src), [dst] "+&r"(dst), [blocks] "+&r"(blocks)
			: [mask] "r"(mask)
			: "r4", "r5", "r6", "r7", "cc", "memory");
		count &= 7;
	}
#endif
	for (unsigned i = 0; i < count; ++i) dst[i] = src[i] | 0x8000;
}

}
