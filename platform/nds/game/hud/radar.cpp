#include "game/hud/radar.h"
#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
#include "backend/radar_row.h"
#include <stddef.h>
#endif

#ifdef SANOPENDREAS_ASMTEST
#include "platform/timing.h"
#endif
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "assets/txdfile.h"
#include "game/hud/hudtex.h"
#include "game/hud/subfb.h"
#include "game/entryexits.h"
#include "game/scm_hud.h"
#include "game/scm_host.h"
#include "game/peddata.h"
#include "game/missions.h"
#include "game/world.h"
#include "game/player.h"
#include "mem/pool.h"

// Port of the CRadar bits we need (gta-reversed Radar.cpp):
//  - world -> radar space: offset from the player rotated so heading is up
//  - map tiles on a 12x12 grid, 500 world units each, indexed SW->NE
//  - dynamic range (180..350) eased toward a speed-based target
//  - blips transformed into radar space, clamped to the disc rim
namespace radar {

// radar disc geometry on the 256x192 screen
static const int CX = 58, CY = 136, R = 50;

// world units per radar pixel ~= range/R; 20.12 fixed point everywhere here.
// The 64px tiles sample 1:1 at range~390 (7.8 u/texel); past that a 32px mip
// keeps the zoomed-out view coherent instead of aliased.
static const int RMIN = 300, RMAX = 900;
static const int MIP_RANGE = 390;         // range > this -> 32px mip tiles
static const int MIP_HYST = 70;           // prefetch the other level this close to the switch

struct Blip {
	bool on;
	s16 x, y;            // world units
	u8 r, g, b;          // square color (sprite == nullptr)
	subfb::Sprite spr;   // decoded sprite, empty = square
	char spriteName[24];
};
static scm::ScriptRadar s_script;
scm::ScriptRadar& script() { return s_script; }

// CRadar::GetActualBlipSprite position override for an interior destination.
static bool mapPosition(const scm::ScriptRadar::Marker& m,float& x,float& y) {
	if (m.target==scm::ScriptRadar::Free || !(m.display&2) ||
	    (s_script.onMission && m.target==scm::ScriptRadar::Contact)) return false;
	x=m.x; y=m.y;
	if (m.entry >= 0 && m.area != 13)
		return entryexits::blipPosition(m.entry, s_script.area, x, y) || s_script.allLevels;
	return s_script.visible(m);
}

static void drawMarker(const scm::ScriptRadar::Marker& m, int x, int y, bool frontend) {
	const auto c = m.tint();
	const int r = m.drawRadius(frontend);
	subfb::rect(x-r-1, y-r-1, 2*r+3, 2*r+3, subfb::rgb(0, 0, 0));
	subfb::rect(x-r, y-r, 2*r+1, 2*r+1, subfb::rgb(c.r, c.g, c.b));
}
static Blip s_blips[16];
static ds::MapPoint* s_points;
static int s_pointCount;
static const struct { const char* icon, *key; } s_types[MAP_TYPE_COUNT] = {
	{ "radar_ammugun", "LG_03" }, { "radar_barbers", "LG_04" },
	{ "radar_burgerShot", "LG_07" }, { "radar_chicken", "LG_11" },
	{ "radar_pizza", "LG_26" }, { "radar_diner", "LG_67" },
	{ "radar_gym", "LG_53" }, { "radar_tshirt", "LG_42" },
	{ "radar_police", "LG_27" }, { "radar_tattoo", "LG_36" },
	{ "radar_saveGame", "LG_32" }, { "radar_modGarage", "LG_24" },
	{ "radar_propertyG", "LG_32" }, { "radar_spray", "LG_34" }, { "radar_centre", "LG_01" }, { "radar_waypoint", "LG_64" },
};
static subfb::Sprite s_pointSprites[MAP_TYPE_COUNT - 2];

static TxdFile s_hudTxd;              // hud.txd directory: blip sprites decode on demand
static subfb::Sprite s_arrow, s_north;

// Tiles are streamed from models/radar.dsrt (pre-baked RGB15, fixed stride)
// into two small pools: the 3x3-ish window of 64px tiles and the 5x5 window
// of 32px mips around the player. A tile is one fseek+fread, never decoded;
// the per-frame byte budget keeps a fast drive from ever stalling a frame.
static const int TILES = 12;
static const int FULL_PX = 64 * 64, MIP_PX = 32 * 32;
static const u32 IO_BUDGET = 12 * 1024;   // bytes per frame (one full tile + mips)

template <int Pixels>
struct RadarTile {
	union {
		u16 px[Pixels];
		alignas(4) unsigned char storage[Pixels * sizeof(u16)];
	};
	u32 lastUse;
	u8 key;
};
using FullTile = RadarTile<FULL_PX>;
using MipTile = RadarTile<MIP_PX>;
static mem::Pool<FullTile> s_fullPool;
static mem::Pool<MipTile> s_mipPool;
static FullTile* s_full[TILES * TILES];
static MipTile* s_mip[TILES * TILES];
static u8 s_present[TILES * TILES];
static FILE* s_file;
static u32 s_fullOff, s_mipOff, s_frame, s_tileLoads;

static float s_range = 180.0f;

static u16 rgb(int r, int g, int b) { return subfb::rgb(r, g, b); }
static u16 s_sea;

// integer sqrt for the circle-row half-width (Q24 -> Q12)
static constexpr int isqrt(u32 v) {
	u32 r = 0, bit = 1 << 30;
	while (bit > v) bit >>= 2;
	while (bit) {
		if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
		else r >>= 1;
		bit >>= 2;
	}
	return (int)r;
}

void resetForNewGame() {
	s_sea = rgb(111, 137, 170);
	s_script.reset();
	memset(s_blips, 0, sizeof s_blips);
	discardTiles();
}

// Release only map pixels. Script blips must survive the scene transition.
void discardTiles() {
	for (auto& tile : s_full) {
		if (tile) s_fullPool.destroy(tile);
		tile = nullptr;
	}
	for (auto& tile : s_mip) {
		if (tile) s_mipPool.destroy(tile);
		tile = nullptr;
	}
}

bool init() {
	resetForNewGame();
	memset(s_present, 0, sizeof s_present);
	if (s_hudTxd.open("game:/models/hud.txd")) {
		mem::Scratch scratch;
		if (!s_arrow.col) hudtex::decodeSprite(s_hudTxd.load("radar_centre", scratch), s_arrow);
		if (!s_north.col) hudtex::decodeSprite(s_hudTxd.load("radar_north", scratch), s_north);
		for (int i = 0; i < MAP_TYPE_COUNT - 2; i++) {
			mem::Scratch iconScratch;
			if (!s_pointSprites[i].col)
				hudtex::decodeSprite(s_hudTxd.load(s_types[i].icon, iconScratch), s_pointSprites[i]);
		}
	}
	if (!s_points) {
		FILE* f = fopen("game:/data/map_points.dpoi", "rb");
		ds::PointHeader h;
		if (f && fread(&h, sizeof h, 1, f) == 1 && h.magic == DS_FOURCC('D', 'P', 'O', 'I') &&
		    h.version == 2 && h.count <= 1024) {
			s_points = (ds::MapPoint*)mem::alloc(h.count * sizeof(ds::MapPoint), mem::TAG_RADAR);
			if (s_points && fread(s_points, sizeof(ds::MapPoint), h.count, f) == h.count)
				s_pointCount = h.count;
			else {
				mem::free(s_points);
				s_points = nullptr;
			}
		}
		if (f) fclose(f);
	}
	if (!s_fullPool.capacity()) {
		s_fullPool.init(mem::budget::RADAR_TILE_SLOTS, mem::TAG_RADAR);
		s_mipPool.init(mem::budget::RADAR_MIP_SLOTS, mem::TAG_RADAR);
	}
	if (!s_file) s_file = fopen("game:/models/radar.dsrt", "rb");
	ds::RadarHeader h;
	if (s_file && fread(&h, sizeof h, 1, s_file) == 1 && h.magic == DS_FOURCC('D', 'S', 'R', 'T') &&
	    h.grid == TILES && h.tileSize == 64 && h.mipSize == 32 &&
	    fread(s_present, 1, TILES * TILES, s_file) == TILES * TILES) {
		s_fullOff = h.fullOffset;
		s_mipOff = h.mipOffset;
	} else {
		memset(s_present, 0, sizeof s_present);
	}
	s_range = RMIN;
	return s_file != nullptr;
}

const char* typeIcon(int type) {
	return (unsigned)type < MAP_TYPE_COUNT ? s_types[type].icon : nullptr;
}

const char* typeLabelKey(int type) {
	return (unsigned)type < MAP_TYPE_COUNT ? s_types[type].key : nullptr;
}

void drawLegendIcon(int type, int x, int y, int size) {
	const subfb::Sprite* icon = (unsigned)type < MAP_TYPE_COUNT - 2 ? &s_pointSprites[type]
		: type == MAP_TYPE_COUNT - 2 ? &s_arrow : nullptr;
	if (icon && icon->col) subfb::blitScaled(*icon, x, y, size, size);
}

// Append active IPL resprays to the static DPOI list for all map views.
static constexpr int SprayIcon = MAP_TYPE_COUNT - 3;
static bool sprayVisible(const scm::Garages& bays, int index) {
	const auto& g = bays.entries[index];
	return g.type == scm::Garage::Respray && !g.workshop() && g.open(bays.noSprays);
}
static bool shopVisible(const ds::MapPoint& p) {
	return p.icon==SprayIcon || (p.icon==0 && missions::completed()>=3);
}
static int pointCount() { return s_pointCount + scm_host::garages().count; }
static ds::MapPoint mapPoint(int index) {
	if (index < s_pointCount) return s_points[index];
	const auto& bays = scm_host::garages();
	index -= s_pointCount;
	if (!sprayVisible(bays, index)) return {0, 0, 255, 0};
	const auto& g = bays.entries[index];
	return {(int16_t)(g.centerX() / 8), (int16_t)(g.centerY() / 8), SprayIcon, 0};
}

int legendTypes(float centerX, float centerY, bool full, u8* out, int capacity) {
	if (s_script.hideFrontend) return 0;
	bool seen[MAP_TYPE_COUNT] = {};
	for (int i = 0, n = pointCount(); i < n; i++) {
		const auto p = mapPoint(i);
		if (!shopVisible(p) && !entryexits::unlocked() && !missions::pointAllowed(p.x, p.y)) continue;
		if (p.icon < MAP_TYPE_COUNT - 2 &&
		    (full || (fabsf(p.x - centerX) < 512 && fabsf(p.y - centerY) < 384)))
			seen[p.icon] = true;
	}
	if (full || (fabsf(player::g.x - centerX) < 512 && fabsf(player::g.y - centerY) < 384))
		seen[MAP_TYPE_COUNT - 2] = true;
	for (const Blip& b : s_blips) {
		if (b.on && (full || (fabsf(b.x - centerX) < 512 && fabsf(b.y - centerY) < 384))) {
			for (int i = 0; i < MAP_TYPE_COUNT; i++)
				if (b.spr.col && !strcmp(b.spriteName, s_types[i].icon)) seen[i] = true;
		}
	}
	int count = 0;
	for (int i = 0; i < MAP_TYPE_COUNT; i++)
		if (seen[i] && count < capacity) out[count++] = (u8)i;
	return count;
}

int legendRadarTypes(u8* out, int capacity) {
	bool seen[MAP_TYPE_COUNT] = {};
	const int reach = (int)(s_range * (R - 9) / R), reach2 = reach * reach;
	const int px = (int)player::g.x, py = (int)player::g.y;
	const bool all = entryexits::unlocked();
	for (int i = 0, n = pointCount(); i < n; i++) {
		const auto p = mapPoint(i);
		if (p.icon >= MAP_TYPE_COUNT - 2 || seen[p.icon]) continue;
		const int dx = p.x - px, dy = p.y - py;
		if (dx > reach || dx < -reach || dy > reach || dy < -reach || dx * dx + dy * dy >= reach2) continue;
		if (shopVisible(p) || all || missions::pointAllowed(p.x, p.y)) seen[p.icon] = true;
	}
	seen[MAP_TYPE_COUNT - 2] = true;
	for (const Blip& b : s_blips) {
		if (!b.on || !b.spr.col) continue;
		for (int i = 0; i < MAP_TYPE_COUNT; i++)
			if (!strcmp(b.spriteName, s_types[i].icon)) seen[i] = true;
	}
	int count = 0;
	for (int i = 0; i < MAP_TYPE_COUNT; i++)
		if (seen[i] && count < capacity) out[count++] = (u8)i;
	return count;
}

// After area teardown the two empty pools can hold
// contiguous animation data until the last actor releases its pose.
static uint32_t s_fullUsed, s_mipUsed;
void* allocSceneAnimation(uint32_t bytes) {
	if (bytes < 16384) return nullptr; // leave the pools for long skeletal tracks
	auto reserve = [&](auto& pool, uint32_t& used) -> void* {
		auto* base = static_cast<unsigned char*>(pool.emptyStorage());
		const uint32_t size = pool.capacity() * sizeof(*pool.at(0));
		if (!base || bytes > size - used) return nullptr;
		void* result = base + used;
		used += (bytes + 3) & ~3u;
		return result;
	};
	if (void* data = reserve(s_fullPool, s_fullUsed)) return data;
	return reserve(s_mipPool, s_mipUsed);
}

void releaseSceneAnimations() { s_fullUsed = s_mipUsed = 0; }

// The radar is hidden throughout PROLOG1. Reserve only unused tiles and
// keep them out of the LRU until world::suspend releases the display lists.
static constexpr u8 SceneTile = 255;
void* borrowSceneTile(unsigned& bytes) {
	if (s_fullUsed || s_mipUsed) return nullptr;
	auto borrow = [&](auto& pool) -> void* {
		auto* t = pool.create();
		if (!t) return nullptr;
		t->key = SceneTile;
		bytes = sizeof t->storage;
		return t->storage;
	};
	if (void* p = borrow(s_fullPool)) return p;
	return borrow(s_mipPool);
}

bool releaseSceneTile(void* storage) {
	auto release = [&](auto& pool) {
		for (int i = 0; i < pool.capacity(); ++i) {
			auto* t = pool.at(i);
			if (t && t->key == SceneTile && t->storage == storage) {
				pool.destroy(t);
				return true;
			}
		}
		return false;
	};
	return release(s_fullPool) || release(s_mipPool);
}

// Least recently used tile that this frame does not need.
template <class T>
static T* victim(mem::Pool<T>& pool) {
	T* best = nullptr;
	pool.forEach([&](T& t) {
		if (t.key != SceneTile && t.lastUse != s_frame && (!best || t.lastUse < best->lastUse)) best = &t;
	});
	return best;
}

template <class T>
static bool loadTile(int key, mem::Pool<T>& pool, T** map, u32 base, u32& budget) {
	if (map[key]) { map[key]->lastUse = s_frame; return true; }
	if (!s_present[key] || !s_file || budget < sizeof(T::px)) return false;
	T* t = pool.create();
	if (!t) {
		t = victim(pool);
		if (!t) return false;
		map[t->key] = nullptr;
	}
	if (fseek(s_file, (long)(base + (u32)key * sizeof(T::px)), SEEK_SET) != 0 ||
	    fread(t->px, 1, sizeof(T::px), s_file) != sizeof(T::px)) {
		pool.destroy(t);
		return false;
	}
	budget -= sizeof(T::px);
	s_tileLoads++;
	t->key = (u8)key;
	t->lastUse = s_frame;
	map[key] = t;
	return true;
}

// Ensures the tiles under the disc (plus a prefetch margin) are resident,
// nearest first, within the frame's I/O budget.
static void stream(float px, float py, float rx, float ry, bool wantFull, bool wantMip, u32& budget) {
	if (s_fullUsed || s_mipUsed) return;
	const int x0 = (int)((px - rx + 3000.0f) / 500.0f), x1 = (int)((px + rx + 3000.0f) / 500.0f);
	const int y0 = (int)((3000.0f - py - ry) / 500.0f), y1 = (int)((3000.0f - py + ry) / 500.0f);
	const int ptx = (int)((px + 3000.0f) / 500.0f), pty = (int)((3000.0f - py) / 500.0f);
	// rings around the player's tile: the visible centre always wins the budget
	for (int ring = 0; ring <= 3; ring++)
		for (int ty = y0; ty <= y1; ty++)
			for (int tx = x0; tx <= x1; tx++) {
				if ((unsigned)tx >= (unsigned)TILES || (unsigned)ty >= (unsigned)TILES) continue;
				const int dx = tx > ptx ? tx - ptx : ptx - tx, dy = ty > pty ? ty - pty : pty - ty;
				if ((dx > dy ? dx : dy) != ring) continue;
				const int key = ty * TILES + tx;
				if (wantFull) loadTile(key, s_fullPool, s_full, s_fullOff, budget);
				if (wantMip) loadTile(key, s_mipPool, s_mip, s_mipOff, budget);
			}
}

void prefetch() {
	u32 budget = 0xFFFFFFFFu;
	s_frame++;
	stream(player::g.x, player::g.y, s_range + 150.0f, s_range + 150.0f, true, true, budget);
}

// Tile data for a grid cell, or nullptr when it isn't resident (yet).
[[maybe_unused]] static const u16* tile(int tx, int ty, bool mip) {
	if ((unsigned)tx >= (unsigned)TILES || (unsigned)ty >= (unsigned)TILES) return nullptr;
	const int key = ty * TILES + tx;
	if (mip) return s_mip[key] ? s_mip[key]->px : nullptr;
	return s_full[key] ? s_full[key]->px : nullptr;
}

static u32 s_blipVersion;

void update() {
	const player::State& p = player::g;
	// dynamic zoom toward speed-based target (DrawMap's range easing);
	// ~360 at rest — a bit wider than PC's 180 so a couple of blocks show
	float target = p.speed * 0.6666f + 340.0f;
	if (target < RMIN) target = RMIN;
	if (target > RMAX) target = RMAX;
	if (s_script.zoom) target = s_script.zoom < 50 ? 50 : s_script.zoom > RMAX ? RMAX : s_script.zoom;
	s_range += (target - s_range) * 0.06f;
	const bool mip = s_range > (float)MIP_RANGE;
	s_frame++;
	if (scm_host::rules().stadium) return;
	u32 budget = IO_BUDGET;
	stream(p.x, p.y, s_range + 150.0f, s_range + 150.0f, !mip || s_range < MIP_RANGE + MIP_HYST, mip || s_range > MIP_RANGE - MIP_HYST, budget);
}

// What the disc shows, quantised (0.5 m, ~0.35 degree, whole range units):
// the HUD repaints the radar only when this changes.
u32 signature() {
	const player::State& p = player::g;
	u32 h = 0x811C9DC5u;
	auto mix = [&](u32 v) { h = (h ^ v) * 0x01000193u; };
	mix((u32)(int)(p.x * 2.0f));
	mix((u32)(int)(p.y * 2.0f));
	mix((u32)((int)(p.heading * 32768.0f / (2.0f * 3.14159265f)) >> 6));
	mix((u32)(int)s_range);
	mix(s_script.version);
	mix(u32(entryexits::playerEntry() + 1));
	mix(scm_host::rules().stadium | (scm_host::rules().gangWars<<1) | (scm_host::rules().war.training<<2));
	const auto& war=scm_host::rules().war;
	if (war.visible()) { mix(war.local.started); mix(war.local.phase); }
	// Scripts can disable a blip even when CJ is outside door range.
	const auto& bays = scm_host::garages();
	for (int i = 0; i < bays.count; ++i)
		if (sprayVisible(bays, i)) mix(i + 1);
	mix(s_blipVersion);
	mix(s_tileLoads);
	mix((u32)world::area() * 2 + (u32)entryexits::unlocked());
	mix((u32)missions::completed());
	return h;
}

// The map proper: for each fb row of the disc, march across in world space.
// Preserve the Q12 rounding of the disc once at compile time.
struct Disc {
	u8 half[R + 1]{};
	constexpr Disc() {
		for (int y = 0; y <= R; ++y) {
			const int v = y * 4096 / R;
			half[y] = (isqrt((1 << 24) - v * v) * R) >> 12;
		}
	}
};
static constexpr Disc disc;
static_assert(CX >= R && CY >= R && CX + R < subfb::W && CY + R < subfb::H);

#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
static_assert(TILES == 12 && offsetof(FullTile, px) == 0 && offsetof(MipTile, px) == 0);

template<int Shift>
static inline void drawRow(u16* dst, int count, int U, int V, int dU, int dV) {
	if constexpr (Shift == 5) radarRow32(dst, count, U, V, dU, dV, s_mip, s_sea);
	else radarRow64(dst, count, U, V, dU, dV, s_full, s_sea);
}
#else
// Walk a tile at a time. A negative step crossing zero wraps the unsigned
// local coordinate, so the same high-bit test handles all four edges.
template<int Shift>
static void drawRow(u16* dst, int count, int U, int V, int dU, int dV) {
	constexpr int bits = 12 + Shift;
	constexpr unsigned mask = (1u << bits) - 1;
	while (count) {
		const u16* px = tile(U >> bits, V >> bits, Shift == 5);
		unsigned u = U & mask, v = V & mask;
		const unsigned startU = u, startV = v;
		do {
			*dst++ = px ? px[((v >> 12) << Shift) | (u >> 12)] : s_sea;
			u += dU;
			v += dV;
		} while (--count && ((u | v) >> bits) == 0);
		U += (int)(u - startU);
		V += (int)(v - startV);
	}
}

#endif

#if defined(SANOPENDREAS_ASMTEST) && defined(SANOPENDREAS_RADAR_BG2)
// Benchmark only. The visible 192 BG3 rows stop at BG2 bitmap base 6.
static_assert(subfb::W * subfb::H * 2 == 6 * 0x4000);
alignas(32) static u16 bitmap[128][128];
static int centerU, centerV, pa, pb, originX, originY;
static bool staged, pending, mipLevel;
static u32 generation;
u32 bgFrames, bgCopies, bgTicks, bgDeferred, bgOverruns;

static void affineMap(int px, int py, int k, int c, int s, int shift, s64 scale, u16* fb) {
	const int u = int((((3000LL << 12) + px) * scale + (1 << 19)) >> 20);
	const int v = int((((3000LL << 12) - py) * scale + (1 << 19)) >> 20);
	const bool mip = shift == 5;
	// A radius of 50 covers at most 58 texels at maximum range.
	if (!staged || mipLevel != mip || generation != s_tileLoads ||
	    abs((u >> 8) - centerU) > 4 || abs((v >> 8) - centerV) > 4) {
		centerU = u >> 8;
		centerV = v >> 8;
		mipLevel = mip;
		generation = s_tileLoads;
		const int size = 1 << shift;
		for (int y = 0; y < 128; ++y) {
			const int ty = centerV + y - 64;
			for (int x = 0; x < 128;) {
				const int tx = centerU + x - 64;
				const int col = tx & (size - 1);
				const int n = size - col < 128 - x ? size - col : 128 - x;
				const u16* src = tile(tx >> shift, ty >> shift, mip);
				if (src) memcpy(bitmap[y] + x, src + (ty & (size - 1)) * size + col, n * 2);
				else for (int i = 0; i < n; ++i) bitmap[y][x+i] = s_sea;
				x += n;
			}
		}
		DC_FlushRange(bitmap, sizeof bitmap);
		staged = pending = true;
	}
	pa = int((k * scale * c + (1LL << 31)) >> 32);
	pb = int((k * scale * s + (1LL << 31)) >> 32);
	originX = u + (64 - centerU) * 256 - pa * CX - pb * CY;
	originY = v + (64 - centerV) * 256 + pb * CX - pa * CY;
	for (int y = -R; y <= R; ++y) {
		const int half = disc.half[abs(y)];
		memset(fb + (CY+y) * subfb::STRIDE + CX - half, 0, (half * 2 + 1) * sizeof(u16));
	}
}

void presentAffine() {
	if (!staged) return;
	const u32 start = timing::ticks();
	if (pending) {
		// Leave headroom after a full 96 KiB HUD upload.
		if (REG_VCOUNT < 192 || REG_VCOUNT > 238) { ++bgDeferred; return; }
		dmaCopy(bitmap, BG_BMP_RAM_SUB(6), sizeof bitmap);
		pending = false;
		++bgCopies;
	}
	REG_BG2CNT_SUB = BG_BMP16_128x128 | BG_BMP_BASE(6) | BG_PRIORITY_1;
	REG_BG2PA_SUB = pa;
	REG_BG2PB_SUB = pb;
	REG_BG2PC_SUB = -pb;
	REG_BG2PD_SUB = pa;
	REG_BG2X_SUB = originX;
	REG_BG2Y_SUB = originY;
	REG_DISPCNT_SUB |= DISPLAY_BG2_ACTIVE;
	bgTicks += timing::ticks() - start;
	if (REG_VCOUNT < 192) ++bgOverruns;
	if (REG_DISPCNT_SUB & DISPLAY_BG2_ACTIVE) ++bgFrames;
}
#endif

static void drawMap() {
	if (scm_host::rules().stadium) {
		for (int y=-R;y<=R;++y) {
			const int half=disc.half[abs(y)];
			subfb::rect(CX-half,CY+y,2*half+1,1,rgb(112,112,112));
		}
		subfb::circle(CX,CY,R+1,rgb(0,0,0));
		subfb::circle(CX,CY,R,rgb(40,40,40));
		return;
	}
	const player::State& p = player::g;
	// mip when a texel would cover more than ~1.4 fb pixels
	const bool mip = s_range > (float)MIP_RANGE;

	const int tileShift = mip ? 5 : 6;
	// world units -> texels of the current level (64 or 32 per 500 units), Q16
	const s64 texPerUnit = ((s64)(1 << tileShift) << 16) / 500;

	// heading -> rotation (radar->world): wx = ox + k*(c*u + s*v)
	// (libnds brads: 32768 = full circle)
	const int brad = (int)(p.heading * 32768.0f / (2.0f * 3.14159265f)) & 0xFFFF;
	const int c = cosLerp((s16)brad), s = sinLerp((s16)brad); // 4.12

	const int kQ = (int)(s_range * 4096.0f / R);           // world units/px, Q12
	const int pxQ = (int)(p.x * 4096.0f), pyQ = (int)(p.y * 4096.0f);
	u16* fb = subfb::frame(CX - R, CY - R, 2 * R + 1, 2 * R + 1);

#if defined(SANOPENDREAS_ASMTEST) && defined(SANOPENDREAS_RADAR_BG2)
	affineMap(pxQ, pyQ, kQ, c, s, tileShift, texPerUnit, fb);
#else
	// incremental marching: world coords step by (dwx,dwy) per screen pixel.
	// u,v are raw px offsets from the disc centre; kQ is already units/px —
	// normalizing by R once more put the radar ~50x too zoomed in (flat map).
	const int dwx = (int)(((s64)kQ * c) >> 12);             // world step/px, Q12
	const int dwy = (int)(((s64)kQ * s) >> 12);
	// the same march in texel space (Q12, origin at the map's NW corner):
	// the inner loop is two adds, two shifts and a lookup per pixel
	const int dU = (int)(((s64)dwx * texPerUnit) >> 16);
	const int dV = (int)(((s64)-dwy * texPerUnit) >> 16);

#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
	static_assert(subfb::STRIDE == 256 && offsetof(RadarMarch, row) == 40);
	const RadarMarch march{pxQ, pyQ, kQ, c, s, int(texPerUnit), dU, dV,
	                       mip ? (const void*)s_mip : (const void*)s_full, s_sea,
	                       mip ? radarRow32 : radarRow64};
	radarDisc(fb + (CY - R) * subfb::STRIDE + CX, disc.half, &march, R);
#else
	for (int j = CY - R; j <= CY + R; j++) {
		const int half = disc.half[j < CY ? CY - j : j - CY];
		const int xs = CX - half;
		// world coords at the row's left edge (radar -> world by heading)
		const int u0 = xs - CX, v = CY - j;                 // px offsets
		const int wx = pxQ + (int)(((s64)kQ * (c * u0 - s * v)) >> 12);
		const int wy = pyQ + (int)(((s64)kQ * (s * u0 + c * v)) >> 12);
		int U = (int)((((s64)wx + (3000 << 12)) * texPerUnit) >> 16);
		int V = (int)((((s64)(3000 << 12) - wy) * texPerUnit) >> 16);
		u16* dst = fb + j * subfb::STRIDE + xs;
		if (mip) drawRow<5>(dst, 2 * half + 1, U, V, dU, dV);
		else drawRow<6>(dst, 2 * half + 1, U, V, dU, dV);
	}
#endif

#endif
	// rim: dark outline + inner shadow, like the PC radardisc border
	subfb::circle(CX, CY, R + 1, rgb(0, 0, 0));
	subfb::circle(CX, CY, R, rgb(40, 40, 40));
}

void streamPauseMap(float centerX, float centerY) {
	s_frame++;
	u32 budget = IO_BUDGET;
	// exactly the 1024 x 768 m the 4 m/px view shows (+ a tile edge): a
	// square 550 m reach wanted up to 16 tiles, the whole pool, and the
	// LRU kept re-reading them (and repainting the bottom screen) every frame
	stream(centerX, centerY, 520.0f, 392.0f, true, false, budget);
}

// Mark the local encounter before icons. Training missions suppress this layer.
static void drawGangArea(int x,int y,int radius) {
	const auto& e=scm_host::rules().war.local;
	const auto colour=e.phase==scm::GangWar::Fighting ? subfb::rgb(255,75,54) : subfb::rgb(255,199,50);
	subfb::circle(x,y,radius,colour);
}

// CRadar::DrawAreaOnRadar. March in world coordinates (Q12) so the
// ownership layer rotates with the map. No additional framebuffer.
static void drawTerritory(float x,float y,float c,float s,bool pause) {
	const auto& rules=scm_host::rules();
	if (!rules.gangWars || rules.stadium || rules.war.training || world::area()) return;
	const int cx=pause ? subfb::W/2 : CX, cy=pause ? subfb::H/2 : CY;
	const int step=pause ? 4*4096 : int(s_range*4096/R);
	const int a=int(c*step), b=int(s*step), ox=int(x*4096), oy=int(y*4096);
	const int reach=pause ? subfb::W/2*step : R*step;
	const u16 green=(rgb(40,192,72)&0x7bde)>>1;
	int count=0;
	const auto* zones=peddata::zoneTable(count);
	for (int i=0;i<count;++i) {
		const auto& z=zones[i];
		if (!z.grove()) continue;
		const int x1=z.x1*4096,x2=z.x2*4096,y1=z.y1*4096,y2=z.y2*4096;
		if (x2<ox-reach || x1>ox+reach || y2<oy-reach || y1>oy+reach) continue;
		const int r=R-1;
		auto* fb=pause ? subfb::frame() : subfb::frame(cx-R,cy-R,2*R+1,2*R+1);
		const int top=pause ? -cy : -r, bottom=pause ? cy-1 : r;
		for (int j=top;j<=bottom;++j) {
			if (pause && (oy-a*j<y1 || oy-a*j>=y2)) continue;
			const int half=pause ? cx : disc.half[abs(j)]-1;
			int wx=ox+b*j-a*half,wy=oy-a*j-b*half;
			auto* row=fb+(cy+j)*subfb::STRIDE+cx;
			for (int k=-half;k<=half-int(pause);++k,wx+=a,wy+=b) {
				if (unsigned(wx-x1)<unsigned(x2-x1) && unsigned(wy-y1)<unsigned(y2-y1))
					row[k]=0x8000 | (green+((row[k]&0x7bde)>>1));
			}
		}
	}
}

void drawPauseMap(float centerX, float centerY) {
	constexpr int step = 4 << 12;
	const s64 texPerUnit = ((s64)64 << 16) / 500;
	const int dU = (int)(((s64)step * texPerUnit) >> 16);
	const int pxQ = (int)(centerX * 4096.0f);
	const int pyQ = (int)(centerY * 4096.0f);
	const int left = pxQ - (subfb::W / 2) * step;
	int north = pyQ + (subfb::H / 2) * step;
	const int U0 = (int)((((s64)left + (3000 << 12)) * texPerUnit) >> 16);
	u16* fb = subfb::frame();
	for (int y = 0; y < subfb::H; y++, north -= step) {
		const int V = (int)((((s64)(3000 << 12) - north) * texPerUnit) >> 16);
		drawRow<6>(fb + y * subfb::STRIDE, subfb::W, U0, V, dU, 0);
	}
	if (!s_script.hideFrontend) {
		drawTerritory(centerX,centerY,1,0,true);
		const auto& war=scm_host::rules().war;
		if (war.visible()) drawGangArea(subfb::W/2+(int)((war.local.x-centerX)*.25f),
		                              subfb::H/2-(int)((war.local.y-centerY)*.25f),11);
		for (int i = 0, n = pointCount(); i < n; i++) {
			const auto p = mapPoint(i);
			if (!shopVisible(p) && !entryexits::unlocked() && !missions::pointAllowed(p.x, p.y)) continue;
			if (p.icon >= MAP_TYPE_COUNT - 2) continue;
			const int x = subfb::W / 2 + (int)((p.x - centerX) / 4.0f);
			const int y = subfb::H / 2 - (int)((p.y - centerY) / 4.0f);
			if ((unsigned)x >= subfb::W || (unsigned)y >= subfb::H) continue;
			const subfb::Sprite& icon = s_pointSprites[p.icon];
			if (icon.col) subfb::blit(icon, x - icon.w / 2, y - icon.h / 2);
		}
		for (const Blip& b : s_blips) {
			if (!b.on) continue;
			const int x = subfb::W / 2 + (b.x - (int)centerX) / 4;
			const int y = subfb::H / 2 - (b.y - (int)centerY) / 4;
			if ((unsigned)x >= subfb::W || (unsigned)y >= subfb::H) continue;
			subfb::rect(x - 3, y - 3, 7, 7, rgb(0, 0, 0));
			subfb::rect(x - 2, y - 2, 5, 5, rgb(b.r, b.g, b.b));
		}
		for (const auto& m : s_script.slots) {
			float wx,wy;
			if (!mapPosition(m,wx,wy)) continue;
			const int x = subfb::W / 2 + (int)((wx - centerX) / 4.f);
			const int y = subfb::H / 2 - (int)((wy - centerY) / 4.f);
			if ((unsigned)x < subfb::W && (unsigned)y < subfb::H) drawMarker(m, x, y, true);
		}
	}
	const int playerX = subfb::W / 2 + (int)((player::g.x - centerX) / 4.0f);
	const int playerY = subfb::H / 2 - (int)((player::g.y - centerY) / 4.0f);
	if ((unsigned)playerX < subfb::W && (unsigned)playerY < subfb::H) {
		subfb::circle(playerX, playerY, 5, rgb(0, 0, 0));
		subfb::circle(playerX, playerY, 3, rgb(255, 255, 255));
	}
}

void drawFullPoints(int left, int top, int size) {
	if (s_script.hideFrontend) return;
	const auto& war=scm_host::rules().war;
	if (war.visible()) drawGangArea(left+((int)war.local.x+3000)*size/6000,
	                              top+(3000-(int)war.local.y)*size/6000,3);
	for (int i = 0, n = pointCount(); i < n; i++) {
		const auto p = mapPoint(i);
		if (!shopVisible(p) && !entryexits::unlocked() && !missions::pointAllowed(p.x, p.y)) continue;
		if (p.icon >= MAP_TYPE_COUNT - 2) continue;
		const int x = left + (p.x + 3000) * size / 6000;
		const int y = top + (3000 - p.y) * size / 6000;
		const subfb::Sprite& icon = s_pointSprites[p.icon];
		if (icon.col) subfb::blitScaled(icon, x - 4, y - 4, 8, 8);
	}
	for (const auto& m : s_script.slots) {
		float wx,wy;
		if (!mapPosition(m,wx,wy)) continue;
		const int x = ((int)wx + 3000) * size / 6000;
		const int y = (3000 - (int)wy) * size / 6000;
		if ((unsigned)x < (unsigned)size && (unsigned)y < (unsigned)size) drawMarker(m, left + x, top + y, true);
	}
}

// world -> radar space (TransformRealWorldPointToRadarSpace):
// u = offset . right = c*ox + s*oy; v = offset . forward = -s*ox + c*oy
static void worldToRadar(float wx, float wy, float& u, float& v, float c, float s) {
	const player::State& p = player::g;
	const float ox = wx - p.x, oy = wy - p.y;
	u = (ox * c + oy * s) / s_range;
	v = (-ox * s + oy * c) / s_range;
}

static void drawSprite(const subfb::Sprite& s, float u, float v, float clamp_r) {
	float d = u * u + v * v;
	if (clamp_r > 0 && d > clamp_r * clamp_r) {
		float m = sqrtf(d);
		u = u / m * clamp_r;
		v = v / m * clamp_r;
	}
	const int x = CX + (int)(u * R) - s.w / 2;
	const int y = CY - (int)(v * R) - s.h / 2;
	subfb::blit(s, x, y);
}

static void drawBlips(float c, float s) {
	const auto& war=scm_host::rules().war;
	if (war.visible() && !world::area()) {
		float u,v;
		worldToRadar(war.local.x,war.local.y,u,v,c,s);
		const int r=(int)(45.f*R/s_range);
		const float limit=(R-r-1)/(float)R;
		if (u*u+v*v<=limit*limit) drawGangArea(CX+(int)(u*R),CY-(int)(v*R),r);
	}
	const float k = R / s_range;
	for (const auto& m : s_script.slots) {
		float wx,wy;
		if (!mapPosition(m,wx,wy)) continue;
		const float dx = wx - player::g.x, dy = wy - player::g.y;
		float u = (dx*c + dy*s) * k, v = (-dx*s + dy*c) * k;
		const float d = u*u + v*v, limit = R - (m.drawRadius() + 1) * 1.415f;
		if (d > limit*limit) {
			if (m.shortRange && !(m.always && s_script.zoom)) continue;
			const float scale = limit / sqrtf(d);
			u *= scale; v *= scale;
		}
		drawMarker(m, CX + (int)u, CY - (int)v, false);
	}
	for (int i = 0; i < 16; i++) {
		const Blip& b = s_blips[i];
		if (!b.on) continue;
		float u, v;
		worldToRadar((float)b.x, (float)b.y, u, v, c, s);
		const float d = u * u + v * v;
		if (d > 1.0f) { const float m = sqrtf(d); u /= m; v /= m; }
		if (b.spr.col) drawSprite(b.spr, u, v, -1);
		else {
			const int x = CX + (int)(u * R), y = CY - (int)(v * R);
			subfb::rect(x - 3, y - 3, 7, 7, rgb(0, 0, 0));
			subfb::rect(x - 2, y - 2, 5, 5, rgb(b.r, b.g, b.b));
		}
	}
}

static void drawPoints(float c, float s) {
	if (world::area() != 0) return;
	const float k = R / s_range, reach = s_range * (R - 9) / R;
	// integer reject first: soft-float math over every map point added up
	const int reachI = (int)reach, reach2 = reachI * reachI;
	const int px = (int)player::g.x, py = (int)player::g.y;
	const bool all = entryexits::unlocked();
#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
	const int circle[] = {px, py, reachI};
	const int transform[] = {int(player::g.x * 256), int(player::g.y * 256),
	                         int(c * k * 65536), int(s * k * 65536)};
#endif
	for (int i = 0, n = pointCount(); i < n; i++) {
#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
		if (i < s_pointCount) {
			i += radarSkipPoints(s_points + i, s_pointCount - i, circle);
			if (i == n) break;
		}
#endif
		const auto p = mapPoint(i);
		if (p.icon >= MAP_TYPE_COUNT - 2) continue;
		const int ix = p.x - px, iy = p.y - py;
		if (ix > reachI || ix < -reachI || iy > reachI || iy < -reachI || ix * ix + iy * iy >= reach2) continue;
		if (!shopVisible(p) && !all && !missions::pointAllowed(p.x, p.y)) continue;
		const subfb::Sprite& icon = s_pointSprites[p.icon];
		if (!icon.col) continue;
#if defined(ARM9) && !defined(SANOPENDREAS_RADAR_CPP)
		const uint64_t uv = radarPoint(transform, p.x, p.y);
		const int u = int32_t(uv), v = int32_t(uv >> 32);
#else
		const float dx = p.x - player::g.x, dy = p.y - player::g.y;
		const int u = int((dx*c + dy*s)*k), v = int((-dx*s + dy*c)*k);
#endif
		subfb::blit(icon, CX + u - icon.w / 2, CY - v - icon.h / 2);
	}
}

#ifdef SANOPENDREAS_ASMTEST
u32 mapUs, mapDraws;
#endif

void draw(bool showBlips) {
#ifdef SANOPENDREAS_ASMTEST
	const u32 start = timing::ticks();
#endif
	drawMap();
#ifdef SANOPENDREAS_ASMTEST
	mapUs += timing::usSince(start);
	++mapDraws;
#endif
	const float c = cosf(player::g.heading), s = sinf(player::g.heading);
	drawTerritory(player::g.x,player::g.y,c,s,false);
	if (!scm_host::rules().stadium) drawPoints(c, s);
	// north indicator on the rim (world-north direction -> radar space)
	if (s_north.col) {
		drawSprite(s_north, s * 0.88f, c * 0.88f, -1);
	}
	if (showBlips) drawBlips(c, s);
	if (s_arrow.col) subfb::blit(s_arrow, CX - s_arrow.w / 2, CY - s_arrow.h / 2);
	else subfb::circle(CX, CY, 3, rgb(255, 255, 255));
}

void setBlip(int id, float x, float y, const char* sprite, u8 r, u8 g, u8 b) {
	if ((unsigned)id >= 16) return;
	Blip& bl = s_blips[id];
	const char* name = sprite ? sprite : "";
	if (bl.on && bl.x == (s16)x && bl.y == (s16)y && bl.r == r && bl.g == g && bl.b == b &&
	    !strncmp(bl.spriteName, name, sizeof bl.spriteName - 1))
		return;   // unchanged: no sprite decode, no radar repaint
	s_blipVersion++;
	hudtex::freeSprite(bl.spr);
	bl = {};
	bl.on = true;
	bl.x = (s16)x; bl.y = (s16)y;
	bl.r = r; bl.g = g; bl.b = b;
	if (sprite && *sprite && s_hudTxd.isOpen()) {
		snprintf(bl.spriteName, sizeof bl.spriteName, "%s", sprite);
		mem::Scratch scratch;
		hudtex::decodeSprite(s_hudTxd.load(sprite, scratch), bl.spr);
	}
}

void clearBlip(int id) {
	if ((unsigned)id >= 16) return;
	if (s_blips[id].on) s_blipVersion++;
	hudtex::freeSprite(s_blips[id].spr);
	s_blips[id] = {};
}

float range() { return s_range; }

int tilesCached() { return s_fullPool.count() + s_mipPool.count(); }
u32 tileLoads() { return s_tileLoads; }

}
