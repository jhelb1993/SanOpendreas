#include <strings.h>
#include "game/peddata.h"
#include "game/scm_rules.h"
#include "backend/traffic_ai.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets/ds_formats.h"
#include "hud/hud.h"
#include "game/player.h"
#include "game/zones.h"
#include "mem/mem.h"
#include "platform/timing.h"

namespace peddata {

using Box=scm::PathSwitches::Box;
static_assert(sizeof(Box)==14 && offsetof(Box,hi)==6 && offsetof(Box,cars)==12 && offsetof(Box,mode)==13);
static_assert(sizeof(PathNode)==16 && offsetof(PathNode,pad)==15 && ROAD_SWITCHED_OFF==1);
static_assert(scm::PathSwitches::Original==0 && scm::PathSwitches::Open==1 && scm::PathSwitches::Closed==2);

static_assert(sizeof(Model) == sizeof(ds::PedModel) && sizeof(Name) == sizeof(ds::PedName) &&
              sizeof(Stat) == sizeof(ds::PedStat) && sizeof(AnimGroup) == sizeof(ds::PedAnimGroup) &&
              sizeof(PopRow) == sizeof(ds::PopRow) && sizeof(Zone) == sizeof(ds::PedZone) &&
              sizeof(PathNode) == sizeof(ds::PathNode) && sizeof(PathCell) == sizeof(ds::PathCell));
static_assert(offsetof(Model, carsMask) == offsetof(ds::PedModel, carsMask) &&
              offsetof(PathNode, firstLink) == offsetof(ds::PathNode, firstLink) &&
              offsetof(Zone, gang) == offsetof(ds::PedZone, gang));

static FILE* s_file;
static ds::PedHeader s_hdr;
static Model* s_models;
static Stat* s_stats;
static AnimGroup* s_anims;
static ds::PedGroup* s_groups;
static uint16_t* s_members;
static Zone* s_zones;
// Only the fields writable by SCM need a reset copy, never a second DPED.
struct ZoneDefaults { uint8_t population, races, dealer, gang[10]; };
static ZoneDefaults* s_zoneDefaults;
static ds::PedGroup* s_carGroups;
static uint16_t* s_carMembers;
static int s_step;
static int s_initWait;
static Stats s_st;
static int s_rowKey = -1;
static PopRow s_row;
static constexpr int CACHE_CELLS = 32, CACHE_RADIUS = 2;
struct PathChunk {
	int16_t cx, cy;
	PathCell cell;
	uint32_t linkFirst, linkCount, bytes;
	PathNode* nodes;
	uint16_t* links;
	bool used;
};
static PathChunk s_paths[2][CACHE_CELLS];
static int s_centerX = -9999, s_centerY = -9999;
struct PendingChunk {
	int16_t cx, cy;
	uint8_t kind, stage;
	PathCell cell;
	uint32_t linkFirst, linkCount;
	PathNode* nodes;
	uint16_t* links;
	bool active;
};
static PendingChunk s_pending;
static int s_nextKind;

static bool readAt(uint32_t off, void* dst, uint32_t n) {
	return s_file && !fseek(s_file, (long)off, SEEK_SET) && fread(dst, 1, n, s_file) == n;
}

// one table per call: allocate + read
template <typename T> static bool table(T*& out, uint32_t off, uint32_t count) {
	const uint32_t n = count * sizeof(T);
	out = (T*)mem::alloc(n ? n : 4, mem::TAG_PED);
	if (!out || !readAt(off, out, n)) return false;
	s_st.bytes += n;
	return true;
}

bool ready() { return s_step == 7; }

static void clearChunk(PathChunk& c) {
	if (!c.used) return;
	mem::free(c.nodes);
	mem::free(c.links);
	s_st.bytes -= c.bytes;
	c = {};
}

static PathChunk* chunk(int kind, int cx, int cy) {
	for (PathChunk& c : s_paths[kind])
		if (c.used && c.cx == cx && c.cy == cy) return &c;
	return nullptr;
}

static void discardPending() {
	mem::free(s_pending.nodes);
	mem::free(s_pending.links);
	s_pending = {};
}

static bool stepChunk() {
	PendingChunk& p = s_pending;
	const int kind = p.kind;
	PathChunk* c = nullptr;
	for (PathChunk& slot : s_paths[kind])
		if (!slot.used) { c = &slot; break; }
	if (!c) return false;
	if (p.stage == 0) {
		const uint32_t cellOff = (kind ? s_hdr.roadCellOffset : s_hdr.cellOffset) +
			(p.cy * s_hdr.gridW + p.cx) * sizeof(PathCell);
		if (!readAt(cellOff, &p.cell, sizeof p.cell)) return false;
		if ((uint32_t)p.cell.first + p.cell.count > (kind ? s_hdr.numRoadNodes : s_hdr.numNodes)) return false;
		if (p.cell.count) {
			p.nodes = (PathNode*)mem::alloc(p.cell.count * sizeof(PathNode), mem::TAG_PED);
			if (!p.nodes) return false;
			p.stage = 1;
			return false;
		}
	}
	if (p.stage == 1) {
		const uint32_t nodeOff = (kind ? s_hdr.roadNodeOffset : s_hdr.nodeOffset) +
			p.cell.first * sizeof(PathNode);
		if (!readAt(nodeOff, p.nodes, p.cell.count * sizeof(PathNode))) return false;
		p.linkFirst = p.nodes[0].firstLink;
		p.linkCount = p.nodes[p.cell.count - 1].firstLink + p.nodes[p.cell.count - 1].numLinks - p.linkFirst;
		if (p.linkFirst + p.linkCount > (kind ? s_hdr.numRoadLinks : s_hdr.numLinks)) return false;
		if (p.linkCount) {
			p.links = (uint16_t*)mem::alloc(p.linkCount * sizeof(uint16_t), mem::TAG_PED);
			if (!p.links) return false;
			p.stage = 2;
			return false;
		}
	}
	if (p.stage == 2 && !readAt((kind ? s_hdr.roadLinkOffset : s_hdr.linkOffset) +
	                            p.linkFirst * sizeof(uint16_t), p.links, p.linkCount * sizeof(uint16_t)))
		return false;
	const auto& paths = scm_host::rules().traffic.paths;
	for (int i=0; i<p.cell.count; ++i) p.nodes[i].pad=p.nodes[i].flags;
	if (paths.count) trafficApplyPaths(p.nodes,p.cell.count,paths.boxes,paths.count*2+kind);
	*c = { p.cx, p.cy, p.cell, p.linkFirst, p.linkCount,
	       p.cell.count * sizeof(PathNode) + p.linkCount * sizeof(uint16_t), p.nodes, p.links, true };
	s_st.bytes += c->bytes;
	s_st.pathLoads++;
	p.nodes = nullptr;
	p.links = nullptr;
	discardPending();
	s_nextKind = 1 - kind;
	return true;
}

static bool service(float x, float y) {
	const int cx = (int)(x - s_hdr.gridX0) / s_hdr.cellSize;
	const int cy = (int)(y - s_hdr.gridY0) / s_hdr.cellSize;
	if (cx < 0 || cy < 0 || cx >= s_hdr.gridW || cy >= s_hdr.gridH) return false;
	if (cx != s_centerX || cy != s_centerY) {
		s_centerX = cx;
		s_centerY = cy;
		if (s_pending.active &&
		    (abs(s_pending.cx - cx) > CACHE_RADIUS || abs(s_pending.cy - cy) > CACHE_RADIUS))
			discardPending();
		for (auto& paths : s_paths)
			for (PathChunk& c : paths)
				if (c.used && (abs(c.cx - cx) > CACHE_RADIUS || abs(c.cy - cy) > CACHE_RADIUS))
					clearChunk(c);
	}
	// Prioritise requested cells inside the resident window, without
	// displacing the player's central cells or starting a second I/O job.
	const auto& area = scm_host::rules().pathRequest;
	if (area.active && !s_pending.active && chunk(0,cx,cy) && chunk(1,cx,cy)) {
		for (int dy=-CACHE_RADIUS; dy<=CACHE_RADIUS; ++dy)
			for (int dx=-CACHE_RADIUS; dx<=CACHE_RADIUS; ++dx) {
				const int xx=cx+dx, yy=cy+dy;
				if (xx<0 || yy<0 || xx>=s_hdr.gridW || yy>=s_hdr.gridH) continue;
				const int left=s_hdr.gridX0+xx*s_hdr.cellSize, bottom=s_hdr.gridY0+yy*s_hdr.cellSize;
				if (left>area.x2 || left+s_hdr.cellSize<area.x1 ||
				    bottom>area.y2 || bottom+s_hdr.cellSize<area.y1) continue;
				for (int k=1; k>=0; --k) if (!chunk(k,xx,yy)) {
					s_pending = {(int16_t)xx,(int16_t)yy,(uint8_t)k,0,{},0,0,nullptr,nullptr,true};
					stepChunk();
					return false;
				}
			}
	}
	if (s_pending.active) { stepChunk(); return false; }
	for (int i = 0; i < 2; i++) {
		const int kind = (i + s_nextKind) & 1;
		for (int radius = 0; radius <= CACHE_RADIUS; radius++)
			for (int dy = -radius; dy <= radius; dy++)
				for (int dx = -radius; dx <= radius; dx++) {
					if (abs(dx) != radius && abs(dy) != radius) continue;
					const int xx = cx + dx, yy = cy + dy;
					if (xx < 0 || yy < 0 || xx >= s_hdr.gridW || yy >= s_hdr.gridH || chunk(kind, xx, yy)) continue;
					s_pending = { (int16_t)xx, (int16_t)yy, (uint8_t)kind, 0, {}, 0, 0, nullptr, nullptr, true };
					stepChunk();
					return false;
				}
	}
	return true;
}

void update(float x, float y) {
	if (!ready()) return;
	const u32 t0 = timing::ticks();
	// Apply changes once to resident nodes. Path lookups remain constant cost.
	static uint32_t revision;
	const auto& paths = scm_host::rules().traffic.paths;
	if (revision != paths.revision) {
		for (int kind = 0; kind < 2; ++kind)
			for (auto& c : s_paths[kind]) if (c.used)
				trafficApplyPaths(c.nodes,c.cell.count,paths.boxes,paths.count*2+kind);
		revision = paths.revision;
	}
	service(x, y);
	s_st.pathUs = (uint16_t)timing::usSince(t0);
	if (s_st.pathUs > s_st.pathPeakUs) s_st.pathPeakUs = s_st.pathUs;
}

void resetForNewGame() {
	if (!ready()) return;
	discardPending();
	for (auto& paths : s_paths)
		for (PathChunk& c : paths)
			if (c.used) clearChunk(c);
	s_centerX = s_centerY = -9999;
	s_initWait = 0;
	s_step = 6; // Keep static tables, preload paths around the new spawn.
}

bool initStep() {
	if (s_step >= 7) return true;   // a second new game: the tables are still there
	bool ok = true;
	switch (s_step++) {
	case 0:
		s_file = fopen("game:/data/peds.dped", "rb");
		if (!s_file || fread(&s_hdr, sizeof s_hdr, 1, s_file) != 1 || s_hdr.magic != DS_FOURCC('D', 'P', 'E', 'D') ||
		    s_hdr.version != 5) {
			hud::log("\x1b[33mpeds.dped missing/old (make assets)\x1b[39m");
			if (s_file) fclose(s_file);
			s_file = nullptr;
			s_step = 99;
			return true;
		}
		return false;
	case 1: ok = table(s_models, s_hdr.modelOffset, s_hdr.numModels) && table(s_stats, s_hdr.statOffset, s_hdr.numStats); break;
	case 2: {
		ok = table(s_anims, s_hdr.animOffset, s_hdr.numAnimGroups) && table(s_groups, s_hdr.groupOffset, s_hdr.numGroups);
		uint32_t members = 0;
		for (int g = 0; ok && g < s_hdr.numGroups; g++)
			if (s_groups[g].first + s_groups[g].count > members) members = s_groups[g].first + s_groups[g].count;
		ok = ok && table(s_members, s_hdr.groupOffset + s_hdr.numGroups * sizeof(ds::PedGroup), members);
		break;
	}
	case 3:
		ok = table(s_zones, s_hdr.zoneOffset, s_hdr.numZones);
		if (ok) for (int i = 0; i < s_hdr.numZones; ++i) s_zones[i].capturedFrom = s_zones[i].noCops = 0;
		break;
	case 4:
		if (s_hdr.numZones) {
			s_zoneDefaults = (ZoneDefaults*)mem::alloc(s_hdr.numZones * sizeof(ZoneDefaults), mem::TAG_PED);
			if (!s_zoneDefaults) { hud::log("SCM zone overrides unavailable"); break; }
			for (int i = 0; i < s_hdr.numZones; ++i) {
				const Zone& z = s_zones[i];
				auto& d = s_zoneDefaults[i];
				d.population = z.popType; d.races = z.races; d.dealer = z.dealer;
				memcpy(d.gang, z.gang, sizeof d.gang);
			}
		}
		break;
	case 5: {
		ok = table(s_carGroups, s_hdr.carGroupOffset, 29);
		uint32_t count = 0;
		for (int g = 0; ok && g < 29; g++)
			if (s_carGroups[g].first + s_carGroups[g].count > count) count = s_carGroups[g].first + s_carGroups[g].count;
		ok = ok && table(s_carMembers, s_hdr.carGroupOffset + 29 * sizeof(ds::PedGroup), count);
		break;
	}
	case 6:
		if (!service(player::g.x, player::g.y)) {
			if (++s_initWait > 900) {
				hud::log("\x1b[31mpeds.dped: path preload failed\x1b[39m");
				s_step = 99;
				return true;
			}
			s_step--;
			return false;
		}
		s_step = 7;
		s_st.models = s_hdr.numModels;
		s_st.nodes = (uint16_t)s_hdr.numNodes;
		s_st.zones = s_hdr.numZones;
		hud::log("peds: %u models %u nodes %u zones %luK", s_st.models, s_st.nodes, s_st.zones,
		         (unsigned long)(s_st.bytes >> 10));
		return true;
	default: return true;
	}
	if (!ok) {
		hud::log("\x1b[31mpeds.dped: read failed\x1b[39m");
		s_step = 99;
		return true;
	}
	return false;
}

const Stats& stats() { return s_st; }
int numModels() { return s_models ? s_hdr.numModels : 0; }
const Model* model(int i) { return (unsigned)i < (unsigned)numModels() ? &s_models[i] : nullptr; }

int findModel(int id) {
	for (int i = 0; i < numModels(); i++)
		if (s_models[i].modelId == id) return i;
	return -1;
}

bool name(int i, Name& out) {
	return (unsigned)i < (unsigned)numModels() && readAt(s_hdr.nameOffset + i * sizeof(ds::PedName), &out, sizeof out);
}

const Stat* stat(int i) {
	if (!s_stats || !s_hdr.numStats) return nullptr;
	return &s_stats[(unsigned)i < s_hdr.numStats ? i : 0];
}

int findAnimGroup(const char* name) {
	if (s_anims)
		for (int i = 0; i < s_hdr.numAnimGroups; ++i)
			if (!strcasecmp(s_anims[i].name, name)) return i;
	return -1;
}

const AnimGroup* animGroup(int i) {
	if (!s_anims || !s_hdr.numAnimGroups) return nullptr;
	return &s_anims[(unsigned)i < s_hdr.numAnimGroups ? i : 0];
}

int groupSize(int g) { return s_groups && (unsigned)g < s_hdr.numGroups ? s_groups[g].count : 0; }
int groupMember(int g, int k) { return (unsigned)k < (unsigned)groupSize(g) ? s_members[s_groups[g].first + k] : -1; }

bool popRow(int zoneType, int weekend, int slot, PopRow& out) {
	if (!s_file || zoneType < 0 || zoneType >= 20) return false;
	const int key = (zoneType * 2 + (weekend ? 1 : 0)) * 12 + (slot % 12);
	if (key != s_rowKey) {
		if (!readAt(s_hdr.popOffset + key * sizeof(ds::PopRow), &s_row, sizeof s_row)) return false;
		s_rowKey = key;
	}
	out = s_row;
	return true;
}

Zone* scriptZone(const char* label) {
	if (!s_zoneDefaults) return nullptr;
	int16_t bounds[4];
	const int index = zones::findInfo(label, bounds);
	if (index < 0) return nullptr;
	auto matches = [&](const Zone& z) {
		return z.x1 == bounds[0] && z.y1 == bounds[1] && z.x2 == bounds[2] && z.y2 == bounds[3];
	};
	if (index < s_hdr.numZones && matches(s_zones[index])) return &s_zones[index];
	// Regional packs omit zones outside the conversion bounds.
	for (int i = 0; i < s_hdr.numZones; ++i)
		if (matches(s_zones[i])) return &s_zones[i];
	return nullptr;
}

void resetScriptZones() {
	if (!s_zoneDefaults) return;
	for (int i = 0; i < s_hdr.numZones; ++i) {
		const auto& d = s_zoneDefaults[i];
		Zone& z = s_zones[i];
		z.capturedFrom = z.noCops = 0;
		z.popType = d.population; z.races = d.races; z.dealer = d.dealer;
		memcpy(z.gang, d.gang, sizeof z.gang);
	}
}

Zone* zoneTable(int& count) {
	count = s_zones ? s_hdr.numZones : 0;
	return s_zones;
}

int numNodes() { return ready() ? (int)s_hdr.numNodes : 0; }
static const PathNode* pathNode(int kind, int i) {
	if (!ready() || i < 0 || (uint32_t)i >= (kind ? s_hdr.numRoadNodes : s_hdr.numNodes)) return nullptr;
	for (const PathChunk& c : s_paths[kind])
		if (c.used && i >= c.cell.first && i - c.cell.first < c.cell.count) return &c.nodes[i - c.cell.first];
	return nullptr;
}
const PathNode* node(int i) { return pathNode(0, i); }
static int pathLink(int kind, const PathNode* n, int k) {
	if (!n || k < 0 || k >= n->numLinks) return -1;
	const uint32_t index = n->firstLink + k;
	for (const PathChunk& c : s_paths[kind])
		if (c.used && index >= c.linkFirst && index - c.linkFirst < c.linkCount)
			return c.links[index - c.linkFirst];
	return -1;
}
int link(const PathNode* n, int k) { return pathLink(0, n, k); }
int numRoadNodes() { return ready() ? (int)s_hdr.numRoadNodes : 0; }
const PathNode* roadNode(int i) { return pathNode(1, i); }
int roadLink(const PathNode* n, int k) { return pathLink(1, n, k); }
int carGroupSize(int g) { return s_carGroups && (unsigned)g < 29 ? s_carGroups[g].count : 0; }
int carGroupMember(int g, int k) { return (unsigned)k < (unsigned)carGroupSize(g) ? s_carMembers[s_carGroups[g].first + k] : -1; }

bool cellRange(float x, float y, float r, int& cx0, int& cy0, int& cx1, int& cy1) {
	if (!ready()) return false;
	const float cs = (float)s_hdr.cellSize;
	cx0 = (int)((x - r - s_hdr.gridX0) / cs);
	cy0 = (int)((y - r - s_hdr.gridY0) / cs);
	cx1 = (int)((x + r - s_hdr.gridX0) / cs);
	cy1 = (int)((y + r - s_hdr.gridY0) / cs);
	if (cx1 < 0 || cy1 < 0 || cx0 >= s_hdr.gridW || cy0 >= s_hdr.gridH) return false;
	if (cx0 < 0) cx0 = 0;
	if (cy0 < 0) cy0 = 0;
	if (cx1 >= s_hdr.gridW) cx1 = s_hdr.gridW - 1;
	if (cy1 >= s_hdr.gridH) cy1 = s_hdr.gridH - 1;
	return true;
}

static_assert(sizeof(PathNode) == 16 && alignof(PathNode) >= 4 && offsetof(PathNode, numLinks) == 12 &&
              offsetof(PathNode, flags) == 14 && PATHNODE_SWITCHED_OFF == 2);
static_assert((ROAD_SWITCHED_OFF | ROAD_BLOCK | ROAD_WATER) == 7);
extern "C" unsigned pedOpenMask(const PathNode*, unsigned);
extern "C" unsigned pedSpawnMask(const PathNode*, unsigned);
extern "C" unsigned trafficOpenMask(const PathNode*, unsigned);
extern "C" unsigned trafficSpawnMask(const PathNode*, unsigned);

PathScan::PathScan(float x, float y, float radius, PathFilter mode) : filter(mode) {
	if (!cellRange(x, y, radius, x0, cy, x1, y1)) {
		cy = 1;
		y1 = 0;
		return;
	}
	cx = x0;
}

unsigned PathScan::nextBlock() {
	const bool road = filter == PathFilter::Road || filter == PathFilter::RoadSpawn;
	for (;;) {
		if (remaining > 0) {
			first += 32;
			nodes += 32;
		} else {
			if (cy > y1) return 0;
			const PathChunk* c = chunk(road, cx, cy);
			if (++cx > x1) { cx = x0; ++cy; }
			if (!c || !c->cell.count) continue;
			nodes = c->nodes;
			first = c->cell.first;
			remaining = c->cell.count;
		}
		const unsigned n = remaining < 32 ? remaining : 32;
		remaining -= n;
		unsigned mask = 0;
		switch (filter) {
		case PathFilter::Ped:       mask = pedOpenMask(nodes, n); break;
		case PathFilter::PedSpawn:  mask = pedSpawnMask(nodes, n); break;
		case PathFilter::Road:      mask = trafficOpenMask(nodes, n); break;
		case PathFilter::RoadSpawn: mask = trafficSpawnMask(nodes, n); break;
		}
		if (mask) return mask;
	}
}

const PathCell* cell(int cx, int cy) {
	const PathChunk* c = chunk(0, cx, cy);
	return c ? &c->cell : nullptr;
}
const PathCell* roadCell(int cx, int cy) {
	const PathChunk* c = chunk(1, cx, cy);
	return c ? &c->cell : nullptr;
}

}
