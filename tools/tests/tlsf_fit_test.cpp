// g++ -std=c++17 -O2 -Wall -Wextra -Isrc tools/tests/tlsf_fit_test.cpp src/mem/tlsf.cpp -o /tmp/tlsf-fit
#include "mem/tlsf.h"
#include <cassert>
#include <cstring>
#include <random>

int main() {
	alignas(64) static unsigned char arena[128 * 1024];
	mem::Tlsf heap;
	heap.init(arena, sizeof arena);
	// An undersized head and a fitting second block share the 4096..4351
	// class. Live guards prevent them from coalescing into a larger block.
	void* fit = heap.alloc(4200, 1);
	void* guard = heap.alloc(64, 1);
	void* small = heap.alloc(4120, 1);
	void* rest = heap.alloc(116 * 1024, 1);
	assert(fit && guard && small && rest);
	heap.free(fit);
	heap.free(small);
	assert(!heap.alloc(4224, 2));
	assert(heap.alloc(4192, 2) == fit);
	assert(heap.usable(fit) >= 4192 && heap.tagOf(fit) == 2 && heap.check());
	heap.free(fit);
	const size_t merged = heap.reclaimable(guard);
	assert(merged >= 4200 + 64 + 4120);
	assert(heap.reclaimable(nullptr) == 0);
	heap.free(guard);
	assert(heap.largestFree() == merged);
	assert(heap.reclaimable(rest) == heap.capacity());
	heap.free(rest);
	assert(heap.check() && !heap.used());

	std::mt19937 rng(42);
	struct Item { void* ptr; size_t size; };
	Item live[80]{};
	for (int step = 0; step < 100000; ++step) {
		const unsigned i = rng() % 80;
		Item& item = live[i];
		if (item.ptr) {
			const auto* data = static_cast<unsigned char*>(item.ptr);
			for (size_t j = 0; j < item.size; ++j) assert(data[j] == i);
			const size_t span = heap.reclaimable(item.ptr);
			assert(span >= heap.usable(item.ptr));
			heap.free(item.ptr);
			assert(heap.largestFree() >= span);
			item = {};
		} else {
			const size_t bytes = 1 + rng() % 12000;
			const size_t alignment = 8u << (rng() % 4);
			void* p = heap.allocAligned(bytes, alignment, 3);
			if (p) {
				assert(heap.usable(p) >= bytes && uintptr_t(p) % alignment == 0);
				memset(p, i, bytes);
				item = {p, bytes};
			}
		}
		assert(heap.check());
	}
	for (Item item : live) heap.free(item.ptr);
	assert(heap.check() && heap.largestFree() == heap.capacity());
}
