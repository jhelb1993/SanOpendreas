#pragma once

#include <nds.h>

extern "C" unsigned gxTintWords(u32* const* words, const u16* base, unsigned count, unsigned tint);
extern "C" unsigned gxPaintWords(u32* list, const u16* offsets, const u8* kinds, unsigned count, const u16* colours);
extern "C" void gxSpriteQuad(volatile u32* texCoord, const v16 (*corners)[3], int width, int height);

namespace gx {
inline void tintWords(u32* const* words, const u16* base, unsigned count, u16 tint) {
	unsigned dirty = gxTintWords(words, base, count, tint);
	while (dirty) {
		DC_FlushRange(words[__builtin_ctz(dirty)], sizeof(u32));
		dirty &= dirty - 1;
	}
}
}
