// Host regression: g++ -std=c++17 tools/tests/gx_strips_test.cpp -o /tmp/gx-strips && /tmp/gx-strips
#include "../../platform/nds/render/strips.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <random>
#include <vector>

using Face = std::array<int, 3>;
using Indices = std::vector<uint16_t>;

// Cyclic rotations preserve winding. Reversed faces must compare unequal.
static Face canonical(int a, int b, int c) {
	return std::min({Face{a,b,c}, Face{b,c,a}, Face{c,a,b}});
}

static int check(const Indices& indices) {
	const int vertices = 1 + *std::max_element(indices.begin(), indices.end());
	std::vector<uint16_t> scratch((gx::stripBytes(vertices, indices.size()) + 1) / 2);
	std::vector<Face> source, result;
	for (size_t i = 0; i < indices.size(); i += 3)
		source.push_back(canonical(indices[i], indices[i+1], indices[i+2]));
	int total = 0;
	bool strip = false;
	Indices run;
	auto begin = [&](bool mode) {
		assert(strip ? run.size() >= 4 : run.size() % 3 == 0);
		run.clear();
		strip = mode;
	};
	auto emit = [&](int v) {
		++total;
		run.push_back(v);
		const int n = run.size();
		if (n < 3 || (!strip && n % 3)) return;
		int a = run[n-3], b = run[n-2];
		if (strip && !(n & 1)) std::swap(a, b);
		result.push_back(canonical(a, b, v));
	};
	assert(gx::emitStrips(indices.data(), indices.size(), vertices, scratch.data(), begin, emit));
	begin(false);
	std::sort(source.begin(), source.end());
	std::sort(result.begin(), result.end());
	assert(source == result && total <= (int)indices.size());
	return total;
}

int main() {
	assert(check({0,1,2, 2,1,3, 2,3,4, 4,3,5, 4,5,6}) == 7);
	assert(check({0,1,2, 1,2,3}) == 6);
	assert(check({0,1,2, 3,4,5}) == 6);
	std::mt19937 rng(719);
	for (int trial = 0; trial < 1000; ++trial) {
		Indices indices(3 * (2 + rng() % 128));
		for (auto& v : indices) v = rng() % 19;
		check(indices);
	}
	uint16_t bad[] = {0,1,2,2,1,9}, scratch[32];
	auto unexpected = [](int) { assert(false); };
	assert(!gx::emitStrips(bad, 6, 4, scratch, unexpected, unexpected));
	assert(!gx::emitStrips(bad, 6, 4, nullptr, unexpected, unexpected));
}
