// g++ -std=c++17 -O2 -Wall -Wextra -ffunction-sections -fdata-sections -Wl,--gc-sections -Itools/hosthud -Iplatform/nds -I. -Isrc tools/tests/radar_affine_test.cpp platform/nds/game/hud/subfb.cpp -o /tmp/radar-affine
// /tmp/radar-affine build/sanopendreas/models/radar.dsrt
// Include the renderer to use its actual disc, mip selection and Q12 rasterizer.
#include "game/hud/radar.cpp"
#include <cstdlib>
static void require(bool condition) {
	if (!condition) { fprintf(stderr, "Radar test failed\n"); abort(); }
}
namespace player { State g{}; }
void TxdFile::close() {} // No sprite files opened by this test.

namespace radar {
static FullTile full[144];
static MipTile small[144];
static u16 bitmap[128][128];
static_assert(subfb::W * subfb::H * 2 + sizeof bitmap == 128 * 1024);

static void load(FILE* file) {
	ds::RadarHeader h{};
	require(fread(&h, sizeof h, 1, file) == 1);
	require(h.magic == DS_FOURCC('D','S','R','T') && h.grid == 12 && h.numTiles == 144);
	require(h.tileSize == 64 && h.mipSize == 32);
	require(fread(s_present, 1, 144, file) == 144);
	s_sea = rgb(111, 137, 170);
	for (int i = 0; i < 144; ++i) {
		if (!s_present[i]) continue;
		require(!fseek(file, h.fullOffset + i * sizeof full[i].px, SEEK_SET));
		require(fread(full[i].px, sizeof full[i].px, 1, file) == 1);
		require(!fseek(file, h.mipOffset + i * sizeof small[i].px, SEEK_SET));
		require(fread(small[i].px, sizeof small[i].px, 1, file) == 1);
		s_full[i] = &full[i];
		s_mip[i] = &small[i];
	}
}

static void checkScriptMarkers() {
	auto& markers = script();
	markers.reset();
	const int h = markers.add(scm::ScriptRadar::Coord, 0, 0, 0, 0, 0);
	markers.scale(h, 1);
	markers.appearance(h, 2);
	auto pixel = [](int x) { return subfb::frame()[CY * subfb::STRIDE + x]; };
	subfb::clear(0);
	drawBlips();
	require(pixel(CX) == rgb(220,40,40) && pixel(CX+1) == pixel(CX));
	require(pixel(CX+2) == rgb(0,0,0) && pixel(CX+3) == 0);
	markers.display(h, 1);
	subfb::clear(0);
	drawBlips();
	require(!pixel(CX));
	markers.display(h, 2);
	markers.scale(h, 5);
	markers.get(h)->x = 3000;
	drawBlips();
	require(pixel(CX+R-6) == rgb(220,40,40) && !pixel(CX+R+1));
	markers.reset();
}

struct Result { int views, pixels, changed, worst, extent, affine12; };
static void compare(Result& result) {
	drawMap();
	const auto& p = player::g;
	const bool mip = s_range > MIP_RANGE;
	const int size = mip ? 32 : 64;
	const int scale = (size << 16) / 500;
	const int brad = (int)(p.heading * 32768.0f / (2.0f * 3.14159265f));
	const int k = int(s_range * 4096.0f / R);
	// Round the same scale and basis to the nearest hardware coefficient.
	auto q8 = [&](int axis) { return int(lround(double(k) * axis * scale / (1LL << 32))); };
	const int a = q8(cosLerp(brad)), b = q8(sinLerp(brad));
	const int u = int(((s64(3000 << 12) + int(p.x * 4096)) * scale + (1 << 19)) >> 20);
	const int v = int(((s64(3000 << 12) - int(p.y * 4096)) * scale + (1 << 19)) >> 20);
	// Ideal centered BG2 with all available tiles resident, no refresh latency.
	for (int y = 0; y < 128; ++y) for (int x = 0; x < 128; ++x) {
		const int i = (u >> 8) + x - 64, j = (v >> 8) + y - 64;
		const u16* px = tile(i >> (mip ? 5 : 6), j >> (mip ? 5 : 6), mip);
		bitmap[y][x] = px ? px[(j & (size-1)) * size + (i & (size-1))] : s_sea;
	}
	const u16* fb = subfb::frame();
	// Controls for the bitmap layout and for quantization of one global matrix.
	const int c = cosLerp(brad), s = sinLerp(brad);
	const int ax = int(lround(double(k) * c * scale / (1LL << 28)));
	const int ay = int(lround(double(k) * s * scale / (1LL << 28)));
	const s64 cx = (3000 << 12) + int(p.x * 4096), cy = (3000 << 12) - int(p.y * 4096);
	const int u12 = (cx * scale + 32768) >> 16, v12 = (cy * scale + 32768) >> 16;
	const int du = (((s64(k) * c) >> 12) * scale) >> 16;
	const int dv = (-((s64(k) * s) >> 12) * scale) >> 16;
	auto sample = [&](int x, int y) {
		x += 64 - (u >> 8);
		y += 64 - (v >> 8);
		require(unsigned(x) < 128 && unsigned(y) < 128);
		return bitmap[y][x];
	};
	int changed = 0;
	for (int y = -R; y <= R; ++y) {
		const int half = disc.half[abs(y)];
		const int startU = ((cx + ((s64(k) * (-c*half + s*y)) >> 12)) * scale) >> 16;
		const int startV = ((cy - ((s64(k) * (-s*half - c*y)) >> 12)) * scale) >> 16;
		for (int x = -half; x <= half; ++x) {
			const int i = ((u & 255) + a*x + b*y) >> 8;
			const int j = ((v & 255) - b*x + a*y) >> 8;
			require(i >= -64 && i < 64 && j >= -64 && j < 64);
			if (abs(i) > result.extent) result.extent = abs(i);
			if (abs(j) > result.extent) result.extent = abs(j);
			if (x*x + y*y > 48*48) continue; // exclude both rim circles
			++result.pixels;
			const u16 reference = fb[(CY+y)*subfb::W+CX+x];
			require(sample((startU + (x+half)*du) >> 12, (startV + (x+half)*dv) >> 12) == reference);
			result.affine12 += sample((u12 + ax*x + ay*y) >> 12, (v12 - ay*x + ax*y) >> 12) != reference;
			changed += bitmap[64+j][64+i] != reference;
		}
	}
	result.changed += changed;
	result.views++;
	if (changed > result.worst) result.worst = changed;
}
}

int main(int argc, char** argv) {
	if (argc != 2) return 2;
	FILE* file = fopen(argv[1], "rb");
	if (!file) return 1;
	radar::checkScriptMarkers();
	radar::load(file);
	fclose(file);
	const float positions[][2] = {{2495,-1664}, {-2000,500}, {2020,1020}, {0.25f,-0.5f}, {2999,-2999}};
	const int ranges[] = {300,340,390,391,600,900};
	for (int range : ranges) {
		radar::Result r{};
		radar::s_range = range;
		for (const auto& pos : positions) {
			player::g.x = pos[0]; player::g.y = pos[1];
			for (int h = 0; h < 64; ++h) {
				player::g.heading = h * (2.0f * 3.14159265f / 64);
				radar::compare(r);
			}
		}
		printf("range=%d views=%d changed=%d/%d worst=%d extent=%d affine12=%d\n",
		       range, r.views, r.changed, r.pixels, r.worst, r.extent, r.affine12);
	}
}
