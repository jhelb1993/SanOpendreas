#pragma once

#include <stddef.h>
#include "render/gxlist.h"

namespace gx {

extern "C" void gxResetVertexTags(void*, unsigned);
extern "C" void gxCachedLitVertex(void*, unsigned, unsigned, ListBuilder*, u32, u32, unsigned, u32*);
extern "C" void vehicleTriangleUV(const int16_t (*)[2], const int*, const s32*, u32*);

// One cache per geometry and frame. The caller keeps the GX previous
// coordinate across compiler yields, while cache entries can be discarded.
template<unsigned N>
struct VertexCache {
	struct Entry { u32 xy; u16 z, tag; };
	u32* previous;
	const int16_t (*positions)[3];
	const void* header;
	const s32* frame;
	unsigned shift, translate;
	Entry entries[N];

	VertexCache(VertexState& state, const int16_t (*pos)[3], const void* h, unsigned e,
	            const s32* matrix = nullptr, bool translationOnly = false)
	    : previous(state.previous), positions(pos), header(h), frame(matrix), shift(e), translate(translationOnly) {
		static_assert(N >= 8 && !(N & (N-1)));
		static_assert(offsetof(VertexCache, entries) == 24 && sizeof(Entry) == 8 && offsetof(Entry, tag) == 6);
		gxResetVertexTags(entries, N);
	}

	void emit(ListBuilder& dl, unsigned v, bool textured, u32 uv, u32 shade, u32* lastColour) {
		gxCachedLitVertex(this, v, N-1, &dl, uv, shade, textured, lastColour);
	}
};

}
