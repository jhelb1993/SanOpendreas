#pragma once

#include "game/collision_types.h"

#ifdef ARM9
#include <stddef.h>
#include "backend/collision_math.h"
#endif

namespace col::internal {

#ifdef ARM9
static_assert(sizeof(Near) == 64 && offsetof(Near, lo) == 40 && offsetof(Near, hi) == 52);
static_assert(sizeof(Node) == 16 && offsetof(Node, min) == 0 && offsetof(Node, max) == 6 &&
              offsetof(Node, a) == 12 && offsetof(Node, b) == 14);
static_assert(offsetof(ColLeafStack, pending) == 4);
static_assert(offsetof(Near, pos) == 0 && offsetof(Near, r) == 12);
#endif

constexpr int32_t WALL_NZ = 2458;

// Callers bound each delta to 0x6000 or less. The signed low
// halfwords and their three-square sum therefore fit without truncation.
inline int32_t distanceSquared(int32_t x, int32_t y, int32_t z) {
#if defined(ARM9)
	return __builtin_arm_smlabb(z, z, __builtin_arm_smlabb(y, y, x * x));
#else
	return x * x + y * y + z * z;
#endif
}

struct View {
	const Sphere* sph;
	const Box* box;
	const Node* node;
	const Face* face;
	const int16_t* vert;
};

inline View view(const Model* model) {
	const uint8_t* p = (const uint8_t*)(model + 1);
	View v;
	v.sph = (const Sphere*)p;
	p += model->numSpheres * sizeof(Sphere);
	v.box = (const Box*)p;
	p += model->numBoxes * sizeof(Box);
	v.node = (const Node*)p;
	p += model->numNodes * sizeof(Node);
	v.face = (const Face*)p;
	p += model->numFaces * sizeof(Face);
	v.vert = (const int16_t*)p;
	return v;
}

inline void toLocal(const Near& n, const int32_t w[3], int32_t l[3]) {
#ifdef ARM9
	colLocal(&n, w, l);
#else
	const int32_t d0 = w[0] - (n.pos[0] >> 5), d1 = w[1] - (n.pos[1] >> 5), d2 = w[2] - (n.pos[2] >> 5);
	for (int k = 0; k < 3; k++)
		l[k] = (d0 * n.r[k * 3] + d1 * n.r[k * 3 + 1] + d2 * n.r[k * 3 + 2]) >> 12;
#endif
}

inline void toWorldDir(const Near& n, const int32_t l[3], int32_t w[3]) {
#ifdef ARM9
	colWorldDir(&n, l, w);
#else
	for (int j = 0; j < 3; j++)
		w[j] = (l[0] * n.r[j] + l[1] * n.r[3 + j] + l[2] * n.r[6 + j]) >> 12;
#endif
}

inline int32_t worldNz(const Near& n, const int16_t nl[3]) {
	return (nl[0] * n.r[2] + nl[1] * n.r[5] + nl[2] * n.r[8]) >> 12;
}

inline bool overlaps(const int16_t mn[3], const int16_t mx[3], const int32_t lo[3], const int32_t hi[3]) {
#ifdef ARM9
	return colOverlap16(mn, mx, lo, hi);
#else
	return lo[0] <= mx[0] && hi[0] >= mn[0] && lo[1] <= mx[1] && hi[1] >= mn[1] && lo[2] <= mx[2] && hi[2] >= mn[2];
#endif
}

inline bool faceOverlaps(const int16_t* const tri[3], const int32_t lo[3], const int32_t hi[3]) {
#ifdef ARM9
	return colFaceBounds(tri, lo, hi);
#else
	for (int k = 0; k < 3; k++) {
		const int32_t a = tri[0][k], b = tri[1][k], c = tri[2][k];
		if ((a < lo[k] && b < lo[k] && c < lo[k]) || (a > hi[k] && b > hi[k] && c > hi[k])) return false;
	}
	return true;
#endif
}

template <bool CanStop = false, class F>
inline void forFaces(const Model* model, const View& v, const int32_t lo[3],
                     const int32_t hi[3], F&& fn, uint32_t* tests = nullptr) {
	if (!model->numNodes) return;
#ifdef ARM9
	ColLeafStack stack;
	stack.count = 1;
	stack.pending[0] = 0;
	while (stack.count) {
		const uint32_t leaf = colNextLeaf(v.node, lo, hi, &stack);
		if (!leaf) break;
		const int first = leaf & 0xffff, count = (leaf >> 16) & 0x7fff;
#else
	uint16_t stack[48];
	int sp = 0;
	stack[sp++] = 0;
	while (sp) {
		const Node& nd = v.node[stack[--sp]];
		if (!overlaps(nd.min, nd.max, lo, hi)) continue;
		if (!(nd.b & 0x8000)) {
			if (sp + 2 <= (int)(sizeof stack / sizeof stack[0])) {
				stack[sp++] = nd.b;
				stack[sp++] = nd.a;
			}
			continue;
		}
		const int first = nd.a, count = nd.b & 0x7fff;
#endif
		for (int fi = first; fi < first + count; ++fi) {
			const Face& face = v.face[fi];
			const int16_t* const tri[3] = { v.vert + face.a * 3, v.vert + face.b * 3, v.vert + face.c * 3 };
			if (tests) ++*tests;
			if (!faceOverlaps(tri, lo, hi)) continue;
			if constexpr (CanStop) {
				if (!fn(face, tri)) return;
			} else fn(face, tri);
		}
	}
}

}
