#include "game/hud/subfb.h"

#include <string.h>
#ifdef GTASADS_ASMTEST
#include "platform/timing.h"
#endif

namespace subfb {

static u16 s_buf[W * H] __attribute__((aligned(32)));  // RAM backbuffer (96KB)
static u16* s_vram;        // B16 bitmap target in VRAM C
// Four scanlines share one horizontal span. Store endpoints in pairs of
// pixels for word-aligned transfers. An exclusive end of zero means clean.
constexpr int BAND = 4;
static_assert(H % BAND == 0 && STRIDE == W && W / 2 <= 255);
struct Span { u8 first, end; };
static Span s_bands[H / BAND];
static bool s_full = true;
static bool s_dirty;

static void mark(int x, int y, int w, int h) {
	if (s_full) return;
	const int x0 = x < 0 ? 0 : x, x1 = x + w > W ? W : x + w;
	const int y0 = y < 0 ? 0 : y, y1 = y + h > H ? H : y + h;
	if (x0 >= x1 || y0 >= y1) return;
	s_dirty = true;
	const int left = x0 / 2, right = (x1 + 1) / 2;
	for (int i = y0 / BAND; i <= (y1 - 1) / BAND; ++i) {
		Span& span = s_bands[i];
		if (!span.end || left < span.first) span.first = left;
		if (right > span.end) span.end = right;
	}
}

void init() {
	videoSetModeSub(MODE_5_2D);
	int id = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgSetPriority(id, 0);
	s_vram = bgGetGfxPtr(id);
	s_full = true;
}

u16* frame() {
	s_full = true;
	return s_buf;
}

u16* frame(int x, int y, int w, int h) {
	mark(x, y, w, h);
	return s_buf;
}

#ifdef GTASADS_ASMTEST
UploadStats uploads;
#endif

static inline void upload(int offset, int pixels) {
	const u32 bytes = pixels * sizeof(u16);
	DC_FlushRange(s_buf + offset, bytes);
	dmaCopy(s_buf + offset, s_vram + offset, bytes);
#ifdef GTASADS_ASMTEST
	uploads.bytes += bytes;
#endif
}

void present() {
	if (!s_full && !s_dirty) return;
#ifdef GTASADS_ASMTEST
	const u32 start = timing::ticks();
#endif
	if (s_full) {
		upload(0, W * H);
	} else {
		for (int i = 0; i < H / BAND; ++i) {
			const Span span = s_bands[i];
			if (!span.end) continue;
			const int offset = i * BAND * STRIDE;
			if (span.first == 0 && span.end == W / 2) {
				// Adjacent full-width bands are contiguous in both buffers.
				const int first = i;
				while (i + 1 < H / BAND && s_bands[i + 1].first == 0 && s_bands[i + 1].end == W / 2) ++i;
				upload(offset, (i - first + 1) * BAND * W);
			} else {
				for (int row = 0; row < BAND; ++row)
					upload(offset + row * STRIDE + span.first * 2, (span.end - span.first) * 2);
			}
		}
	}
	memset(s_bands, 0, sizeof s_bands);
	s_full = s_dirty = false;
#ifdef GTASADS_ASMTEST
	uploads.ticks += timing::ticks() - start;
	++uploads.count;
	if (REG_VCOUNT < 192) ++uploads.overruns;
#endif
}

void clear(u16 c) {
	u16* p = frame();
	// 32-bit fill: two identical pixels per word
	u32 w = (u32)c | ((u32)c << 16);
	for (int i = 0; i < W * H / 2; i++) ((u32*)p)[i] = w;
}

void pixel(int x, int y, u16 c) {
	if ((unsigned)x < (unsigned)W && (unsigned)y < (unsigned)H)
		frame(x, y, 1, 1)[y * STRIDE + x] = c;
}

void hline(int x, int y, int w, u16 c) {
	if ((unsigned)y >= (unsigned)H || w <= 0) return;
	if (x < 0) { w += x; x = 0; }
	if (x + w > W) w = W - x;
	if (w <= 0) return;
	u16* p = frame(x, y, w, 1) + y * STRIDE + x;
	for (int i = 0; i < w; i++) p[i] = c;
}

void rect(int x, int y, int w, int h, u16 c) {
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > W) w = W - x;
	if (y + h > H) h = H - y;
	if (w <= 0 || h <= 0) return;
	mark(x, y, w, h);
	const u32 w2 = (u32)c | ((u32)c << 16);
	for (int j = 0; j < h; j++) {
		u16* p = s_buf + (y + j) * STRIDE + x;
		int n = w;
		if ((uintptr_t)p & 2) { *p++ = c; n--; }      // align to a word
		u32* q = (u32*)p;
		for (; n >= 2; n -= 2) *q++ = w2;           // two pixels per store
		if (n) *(u16*)q = c;
	}
}

static inline u16 blend(u16 dst, u16 src, u8 a) {
	// a in 0..256 domain
	if (a >= 255) return src;
	if (!a) return dst;
	const int dr = dst & 31, dg = (dst >> 5) & 31, db = (dst >> 10) & 31;
	const int sr = src & 31, sg = (src >> 5) & 31, sb = (src >> 10) & 31;
	return (u16)(((dr * (256 - a) + sr * a) >> 8) |
	           (((dg * (256 - a) + sg * a) >> 8) << 5) |
	           (((db * (256 - a) + sb * a) >> 8) << 10) | BIT(15));
}

void rectBlend(int x, int y, int w, int h, u16 c, u8 a) {
	if (x < 0) { w += x; x = 0; }
	if (y < 0) { h += y; y = 0; }
	if (x + w > W) w = W - x;
	if (y + h > H) h = H - y;
	if (w <= 0 || h <= 0) return;
	mark(x, y, w, h);
	for (int j = 0; j < h; j++) {
		u16* p = s_buf + (y + j) * STRIDE + x;
		for (int i = 0; i < w; i++) p[i] = blend(p[i], c, a);
	}
}

void circle(int cx, int cy, int r, u16 c) {
	mark(cx - r, cy - r, 2 * r + 1, 2 * r + 1);
	auto point = [c](int x, int y) {
		if ((unsigned)x < W && (unsigned)y < H) s_buf[y * STRIDE + x] = c;
	};
	int x = r, y = 0, d = 1 - r;
	while (x >= y) {
		point(cx + x, cy + y); point(cx - x, cy + y);
		point(cx + x, cy - y); point(cx - x, cy - y);
		point(cx + y, cy + x); point(cx - y, cy + x);
		point(cx + y, cy - x); point(cx - y, cy - x);
		y++;
		if (d < 0) d += 2 * y + 1;
		else { x--; d += 2 * (y - x) + 1; }
	}
}

void blit(const Sprite& s, int x, int y) {
	mark(x, y, s.w, s.h);
	for (int j = 0; j < s.h; j++) {
		const int dy = y + j;
		if ((unsigned)dy >= (unsigned)H) continue;
		u16* dst = s_buf + dy * STRIDE;
		for (int i = 0; i < s.w; i++) {
			const int dx = x + i;
			if ((unsigned)dx >= (unsigned)W) continue;
			const u8 a = s.alpha[j * s.w + i];
			if (a) dst[dx] = blend(dst[dx], s.col[j * s.w + i], a);
		}
	}
}

void blitScaled(const Sprite& s, int x, int y, int w, int h) {
	mark(x, y, w, h);
	// 16.16 src stepping: adds, not per-pixel divides
	const u32 xStep = ((u32)s.w << 16) / (u32)w;
	const u32 yStep = ((u32)s.h << 16) / (u32)h;
	u32 jy = 0;
	for (int j = 0; j < h; j++) {
		const int dy = y + j;
		const int sy = (int)(jy >> 16);
		jy += yStep;
		if ((unsigned)dy >= (unsigned)H) continue;
		const u16* crow = s.col + sy * s.w;
		const u8* arow = s.alpha + sy * s.w;
		u16* dst = s_buf + dy * STRIDE;
		u32 ix = 0;
		for (int i = 0; i < w; i++) {
			const int dx = x + i;
			const int sx = (int)(ix >> 16);
			ix += xStep;
			if ((unsigned)dx >= (unsigned)W) continue;
			const u8 a = arow[sx];
			if (a) dst[dx] = blend(dst[dx], crow[sx], a);
		}
	}
}

void blitRot(const Sprite& s, int cx, int cy, int brad) {
	// inverse-map each dst pixel of the sprite's bbox through the rotation
	const int sn = sinLerp(brad), cs = cosLerp(brad); // 12.4 fixed
	const int hw = s.w / 2, hh = s.h / 2, r = hw > hh ? hw : hh;
	mark(cx - r, cy - r, 2 * r + 1, 2 * r + 1);
	for (int j = -r; j <= r; j++) {
		const int dy = cy + j;
		if ((unsigned)dy >= (unsigned)H) continue;
		for (int i = -r; i <= r; i++) {
			const int dx = cx + i;
			if ((unsigned)dx >= (unsigned)W) continue;
			// rotate (i,j) back into sprite space (brad rotates counter-clockwise)
			const int sx = ( i * cs + j * sn) / 4096 + hw;
			const int sy = (-i * sn + j * cs) / 4096 + hh;
			if ((unsigned)sx >= (unsigned)s.w || (unsigned)sy >= (unsigned)s.h) continue;
			const u8 a = s.alpha[sy * s.w + sx];
			if (a) {
				u16* dst = s_buf + dy * STRIDE + dx;
				*dst = blend(*dst, s.col[sy * s.w + sx], a);
			}
		}
	}
}

void mask(int x, int y, int w, int h, const u8* cov, int pitch, u16 c, u8 ga) {
	mark(x, y, w, h);
	// pre-clip once: the inner loop runs per glyph stamp, so no per-pixel
	// bounds checks in here. ga multiplies the coverage (name fades reuse
	// the cached glyph maps without re-rasterizing per alpha step)
	const int x0 = x < 0 ? 0 : x, x1 = x + w > W ? W : x + w;
	const int y0 = y < 0 ? 0 : y, y1 = y + h > H ? H : y + h;
	for (int j = y0; j < y1; j++) {
		u16* dst = s_buf + j * STRIDE;
		const u8* row = cov + (j - y) * pitch;
		for (int i = x0; i < x1; i++) {
			const int a = (row[i - x] * ga) >> 8;
			if (a) dst[i] = blend(dst[i], c, (u8)a);
		}
	}
}

}
