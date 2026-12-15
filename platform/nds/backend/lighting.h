#pragma once

#include <nds.h>

extern "C" unsigned gxTintWords(u32* const* words, const u16* base, unsigned count, unsigned tint);
extern "C" unsigned gxPaintWords(u32* list, const u16* offsets, const u8* kinds, unsigned count, const u16* colours);
extern "C" void gxSpriteQuad(volatile u32* texCoord, const v16 (*corners)[3], int width, int height);

extern "C" void gxGroundQuad(volatile u32* texCoord, u32 a, u32 b, u32 uv);

namespace gx {
inline u32 pack16(int x, int y) {
	return u16(x) | (u32(u16(y)) << 16);
}
inline void groundQuad(int ax, int az, int bx, int bz, int tw, int th) {
	gxGroundQuad(&GFX_TEX_COORD, pack16(ax, az), pack16(bx, bz), pack16(tw, th));
}

inline void tintWords(u32* const* words, const u16* base, unsigned count, u16 tint) {
	unsigned dirty = gxTintWords(words, base, count, tint);
	while (dirty) {
		DC_FlushRange(words[__builtin_ctz(dirty)], sizeof(u32));
		dirty &= dirty - 1;
	}
}
}
