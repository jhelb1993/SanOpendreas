#pragma once

#include <stdint.h>
#include <string.h>

namespace gx {

// Scratch layout: one head per vertex, one link per directed edge, and
// one visited flag per triangle. Indices must identify all vertex attributes.
inline uint32_t stripBytes(uint32_t vertices, uint32_t count) {
	return 2 * (vertices + count) + count / 3;
}

// Build within one opaque material. A shared edge must be oppositely
// oriented. The GX reverses winding on every other triangle of a strip.
template<class Begin, class Vertex>
bool emitStrips(const uint16_t* index, uint32_t count, uint32_t vertices, void* scratch,
                Begin begin, Vertex vertex) {
	if (!scratch || count < 6 || count >= UINT16_MAX || count % 3) return false;
	auto* head = static_cast<uint16_t*>(scratch);
	auto* link = head + vertices;
	auto* used = reinterpret_cast<uint8_t*>(link + count);
	memset(head, 0xff, vertices * sizeof(*head));
	memset(used, 0, count / 3);
	for (uint32_t i = 0; i < count; ++i) {
		if (index[i] >= vertices) return false;
		link[i] = head[index[i]];
		head[index[i]] = i;
	}
	auto adjacent = [&](int a, int b, int& third) {
		if (a == b) return -1;
		for (int i = head[a]; i != UINT16_MAX; i = link[i]) {
			const int t = i / 3;
			if (used[t]) continue;
			const int j = i + (i % 3 == 2 ? -2 : 1);
			if (index[j] != b) continue;
			const int c = index[3 * t + 3 - (i % 3) - (j % 3)];
			if (c == a || c == b) continue;
			third = c;
			return t;
		}
		return -1;
	};
	bool triangles = false;
	for (uint32_t t = 0; t < count / 3; ++t) {
		if (used[t]) continue;
		used[t] = 1;
		const auto* face = index + 3 * t;
		int r = 0, next = -1, a = 0, b = 0, c = 0;
		for (; r < 3; ++r) {
			a = face[(r + 1) % 3];
			b = face[(r + 2) % 3];
			if (face[r] == a || face[r] == b || a == b) break;
			next = adjacent(b, a, c);
			if (next >= 0) break;
		}
		if (next < 0) {
			if (!triangles) begin(false);
			triangles = true;
			for (int k = 0; k < 3; ++k) vertex(face[k]);
			continue;
		}
		begin(true);
		triangles = false;
		vertex(face[r]);
		vertex(a);
		vertex(b);
		bool odd = true;
		do {
			used[next] = 1;
			vertex(c);
			a = b;
			b = c;
			odd = !odd;
			next = odd ? adjacent(b, a, c) : adjacent(a, b, c);
		} while (next >= 0);
	}
	return true;
}

}
