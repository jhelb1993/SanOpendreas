// g++ -std=c++17 -O2 -Itools/hosthud -Iplatform/nds tools/tests/subfb_test.cpp platform/nds/game/hud/subfb.cpp -o /tmp/subfb-test
#include "game/hud/subfb.h"

#include <cassert>
#include <cstdio>
#include <cstring>

using namespace subfb;

alignas(32) static u16 screen[W * H];
static unsigned bytes, transfers;
static const void* flushed;
static u32 flushSize;

int bgInitSub(int layer, BgType, BgSize, int, int) { return layer; }
u16* bgGetGfxPtr(int) { return screen; }
void DC_FlushRange(const void* p, u32 size) {
	flushed = p;
	flushSize = size;
}
void dmaCopy(const void* src, void* dst, u32 size) {
	assert(src == flushed && size == flushSize);
	assert(size && !(size % 4) && !((uintptr_t)src % 4) && !((uintptr_t)dst % 4));
	assert((u16*)dst >= screen && (u16*)dst + size / 2 <= screen + W * H);
	memcpy(dst, src, size);
	flushed = nullptr;
	bytes += size;
	transfers++;
}

int main() {
	init();
	const u16* reference = frame();
	auto check = [&] {
		bytes = transfers = 0;
		present();
		assert(!memcmp(screen, reference, sizeof screen));
		const unsigned copied = bytes;
		present();
		assert(bytes == copied);
	};
	clear(0x8001);
	check();
	assert(bytes == sizeof screen && transfers == 1);
	pixel(-1, 10, 1);
	rect(0, H, 4, 5, 2);
	check();
	assert(!bytes);
	rect(0, 76, 120, H - 76, 0x8abc);
	check();
	assert(bytes && bytes <= sizeof screen / 3);
	frame(255, 191, 1, 1)[W * H - 1] = 0xff00;
	check();
	assert(bytes < W * 2);
	rect(0, 40, W, 12, 0x8100);
	check();
	assert(transfers == 1);
	u16 colors[9 * 7];
	u8 alpha[9 * 7];
	for (int i = 0; i < 9 * 7; ++i) {
		colors[i] = 0x8000 + 37 * i;
		alpha[i] = (u8)(i * 97);
	}
	Sprite spr = {9, 7, colors, alpha};
	u32 seed = 42;
	auto random = [&] { seed = seed * 1664525u + 1013904223u; return int(seed >> 8); };
	for (int i = 0; i < 4096; ++i) {
		int x = random() % (W + 40) - 20, y = random() % (H + 40) - 20;
		const u16 c = random() | 0x8000;
		switch (i % 9) {
			case 0: pixel(x, y, c); break;
			case 1: hline(x, y, 43, c); break;
			case 2: rect(x, y, 73, 21, c); break;
			case 3: rectBlend(x, y, 39, 29, c, 90); break;
			case 4: circle(x, y, 51, c); break;
			case 5: blit(spr, x, y); break;
			case 6: blitScaled(spr, x, y, 23, 33); break;
			case 7: blitRot(spr, x, y, random() % 32768); break;
			case 8: mask(x, y, 9, 7, alpha, 9, c); break;
		}
		if (i % 3) check();
	}
	frame()[0] = 0x8181;
	check();
	assert(bytes == sizeof screen);
	memset(screen, 0, sizeof screen);
	init();
	check();
	assert(bytes == sizeof screen);
	puts("HUD partial uploads match the full framebuffer");
}
