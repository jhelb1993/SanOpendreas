// g++ -std=c++17 -Wall -Wextra -Isrc tools/tests/frameskip_test.cpp -o /tmp/frameskip_test
#include "game/menu/frameskip.h"
#include <cassert>

int main() {
	using F = FrameSkip;
	assert(F::cycle(F::Off, -1) == F::Two);
	assert(F::cycle(F::Two, 1) == F::Off);
	assert(F::cycle(F::Off, 0) == F::Auto);
	F skip;
	for (uint32_t i=0; i<12; ++i) assert(skip.draw(F::Off, true, i*4));
	for (uint32_t i=0; i<12; ++i) assert(skip.draw(F::One, true, i) == (i%2 == 0));
	for (uint32_t i=0; i<12; ++i) assert(skip.draw(F::Two, true, i) == (i%3 == 0));
	assert(skip.draw(F::Two, true, 12));
	assert(skip.draw(F::Two, false, 13)); // forced presentation
	assert(skip.draw(F::Two, true, 14));  // first gameplay frame
	assert(skip.draw(F::Off, true, 15));  // cancel pending repeats
	assert(skip.draw(F::Auto, true, 16));
	assert(skip.draw(F::Auto, true, 18));
	assert(!skip.draw(F::Auto, true, 21));
	assert(skip.draw(F::Auto, true, 28)); // never skip twice in Auto
	assert(skip.draw(F::Auto, false, 35));
	assert(skip.draw(F::Auto, true, UINT32_MAX-1));
	assert(!skip.draw(F::Auto, true, 1));
}
