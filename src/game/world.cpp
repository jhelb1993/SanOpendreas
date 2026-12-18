#include "game/world.h"
#include "game/road_props.h"
#include "backend/prop_motion.h"
#include "backend/math.h"
#include "game/scm_events.h"
#include "game/scene_search.h"
#include "game/scm_ipl.h"
#include "game/scm_host.h"

#include <algorithm>
#include <iterator>
#include <limits.h>
#include <math.h>
#include <nds.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "backend/texture_cache.h"
#include "assets/ds_formats.h"
#include "assets/model.h"
#include "backend/world_math.h"
#ifdef SANOPENDREAS_ASMTEST
#include "backend/skin_build.h"
#endif
#include "assets/texture.h"
#include "game/collision.h"
#include "game/collision_internal.h"
#include "game/cutscene.h"
#include "game/timecycle.h"
#include "game/debugopts.h"
#include "game/player.h"
#include "game/hud/radar.h"
#include "game/streaming.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/fs.h"
#include "platform/timing.h"
#include "platform/video.h"
#include "render/gxcache.h"

namespace world {

using namespace mem::budget;

// ----------------------------------------------------------------------------
// Data
// ----------------------------------------------------------------------------
static constexpr uint16_t NONE = 0xFFFF;
static constexpr uint16_t TEX_BUSY = 0xFFFE;
static constexpr int MAX_MODEL_TEX = 12;     // unique textures per map model (rest draws untextured)
static constexpr int VIEW_SLOT = 13;         // matrix stack slot holding the view (CJ uses 14..30)
static constexpr int SECTOR_MARGIN = 40;     // m added to the view distance for the sector window
static constexpr int MAX_WANTS = 8;
static constexpr int MAX_LOADING = 8;
static constexpr u32 MODEL_READ_BYTES = 16 * 1024;
static constexpr u32 UPDATE_US = 3000;       // streaming CPU per in-game frame
static constexpr u32 PRELOAD_US = 8000;      // per loading-screen slice
static constexpr u32 UPLOAD_BYTES = 24 * 1024; // texture bytes per vblank
static constexpr u32 PRELOAD_MAX_VBLANKS = 600;

// Runtime only. Two reserved slot codes keep reload accounting across evictions.
static constexpr uint16_t NEVER_LOADED = 511, EVICTED = 510;
static_assert(WORLD_MODEL_SLOTS <= EVICTED);
struct ModelLite {
	uint16_t drawDist, radius;
	uint8_t on, off;
	uint16_t detail : 7;
	uint16_t slot : 9;
	uint16_t slotIndex() const { return slot < EVICTED ? slot : NONE; }
};
static_assert(sizeof(ModelLite) == 8);

enum : uint8_t { DETAIL_WIRES = 1, DETAIL_CLUTTER = 2, DETAIL_POLES = 4, SURFACE = 8, GARAGE_DOOR = 16, TERMINAL = 32, FRONT = 64 };

static bool starts(const char* name, const char* prefix) {
	return strncmp(name, prefix, strlen(prefix)) == 0;
}

static uint8_t detailKind(const char* name) {
	if (!strcmp(name, "airport_int2")) return TERMINAL;
	if (!strcmp(name, "airport_front")) return FRONT;
	// Stock IPL garage shutters. Shared door models are matched by position at runtime.
	static const char* const doors[] = {
		"vgsespdr01", "vgwspry1", "spraydoor_law2", "lawnspraydoor1", "laespraydoor1",
		"cxf_spraydoor1", "ce_spraydoor1", "modshopdoor1_sfs", "sprayshpdr2_sfse", "spdr_sfw",
		"cjgaragedoor", "cmdgrgdoor_lvs", "vgsesvehse1", "vgswsvehse1", "vgwsavehsedor", "vgswsvehse04", "burg_lkupdoor", "bombdoor_las",
		"ce_safedoor01", "cn2_savgardr1_", "cn2_savgardr2_", "ghostgardoor", "burbdoor",
		"burbdoor2", "bombdoor02", "pier69gdr", "michdr", "savehousegdoor_sfs",
		"modshopdoor_sfse", "burgalrydoor_sfs", "sfse_hub_grgdoor02", "hbgdsfs",
		"garagdoor1_lawn", "lckupgrgdoor_lvs", "vgwbom1", "vgwbom2", "modlas2", "santagard_law2", "mul_las",
		"modlas", "lascarl", "jud_lan", "count_ammundoor", "fdorsfe", "sav1sfe", "tbnsfs", "sav1sfw"
	};
	for (auto door : doors) if (!strcasecmp(name, door)) return GARAGE_DOOR;
	if ((strstr(name, "road") || strstr(name, "landhub") || strstr(name, "freeway") ||
	     strstr(name, "highway") || strstr(name, "bridg") || strstr(name, "pavement")) &&
	    !strstr(name, "alpha") && !strstr(name, "sign")) return SURFACE;
	if (((strstr(name, "wire") && !strstr(name, "fence") &&
	      !starts(name, "scumwires") && !starts(name, "induswire") && !starts(name, "lawnwires")) ||
	     starts(name, "cables") || starts(name, "des_powercable_")))
		return DETAIL_WIRES;
	if (starts(name, "telgrphpole") || starts(name, "tlgraphpole") ||
	    starts(name, "vgstlgraphpole") || starts(name, "vgntelepole") || starts(name, "sftelepole"))
		return DETAIL_POLES;
	if (starts(name, "cardboardbox") || starts(name, "blackbag") || starts(name, "proc_rubbish") ||
	    starts(name, "rubbish_box") || starts(name, "cj_rubbish") || starts(name, "cj_skip_rubbish") ||
	    starts(name, "cj_dump") || starts(name, "dyn_dumpster") || starts(name, "dyn_box_pile") ||
	    starts(name, "dyn_crate") || !strcmp(name, "dump1") || !strcmp(name, "bin1") ||
	    !strcmp(name, "cj_bin1") || !strcmp(name, "wastebin") ||
	    !strcmp(name, "woodenbox") || !strcmp(name, "dyn_boxes"))
		return DETAIL_CLUTTER;
	return 0;
}

enum : uint8_t { SLOT_FREE, SLOT_READING, SLOT_LOADING, SLOT_READY, SLOT_FAILED };
struct Slot {
	uint16_t model;
	uint8_t state, numTex;
	int8_t scaleExp;          // list vertices are v16 * 2^scaleExp
	uint8_t hingeDoor : 1;
	uint8_t segmented : 1;
	uint8_t baked : 1;
	uint16_t tris;
	u32* list;
	uint32_t listBytes;
	void* blob;               // DMDL while LOADING
	mdl::Model* view;         // parsed view while LOADING
	uint32_t lastUse;
	int32_t priority;         // distance to closest visible instance while loading
	// File metadata expires after finishRead. Only READY slots expose
	// geometry bounds. FAILED slots retain the retry threshold instead.
	struct Read { uint32_t offset, size, done; uint16_t txd; bool interior; };
	struct Bounds { int32_t center[3], radius; }; // SA 20.12, radius in 1/16 m
	struct Failure { uint32_t bytes; bool retry; };
	union { Read read; Bounds bounds; Failure failure; };
	uint16_t tex[MAX_MODEL_TEX];
};

static_assert(sizeof(Slot) == 72 && offsetof(Slot, state) == 2 && offsetof(Slot, numTex) == 3 &&
              offsetof(Slot, lastUse) == 24 && offsetof(Slot, priority) == 28 &&
              offsetof(Slot, read) == 32 && offsetof(Slot::Read, size) == 4 &&
              offsetof(Slot::Read, done) == 8 && offsetof(Slot, tex) == 48);
static_assert(SLOT_FREE == 0 && SLOT_READING == 1 && SLOT_LOADING == 2 && SLOT_READY == 3 && SLOT_FAILED == 4);
extern "C" {
int worldFreeSlot(const Slot*, unsigned);
int worldReadSlot(const Slot*, unsigned);
int worldParseSlot(const Slot*, unsigned);
int worldEvictionSlot(const Slot*, unsigned, uint32_t, uint32_t, bool);
uint32_t worldSlotCounts(const Slot*, unsigned);
int worldQueuedTexture(const Slot*, unsigned, const void*);
}

enum : uint8_t { TEX_FREE, TEX_QUEUED, TEX_STAGED, TEX_READY, TEX_FAILED };
struct TexEntry {
	uint32_t nameHash;
	uint16_t txd, refs;
	uint8_t state, hasPal, pad[2];
	// STAGED owns the temporary DTEX. READY owns the uploaded texture.
	union { void* staging; tex::Texture* t; };
	// Upload consumes the file range before caching GX registers.
	union { uint32_t offset; uint32_t param; };
	union { uint32_t size; uint32_t pal; };
	uint32_t lastUse;
};
static_assert(sizeof(TexEntry) == 28 && offsetof(TexEntry, nameHash) == 0 && offsetof(TexEntry, state) == 8);

static_assert(offsetof(TexEntry, txd) == 4 && offsetof(TexEntry, refs) == 6 && offsetof(TexEntry, lastUse) == 24);
static_assert(TEX_FREE == 0 && TEX_QUEUED == 1 && TEX_STAGED == 2 && TEX_READY == 3 && TEX_FAILED == 4);

using Inst = Instance;
static_assert(sizeof(Inst) == sizeof(ds::WorldInstance) && sizeof(Inst) == 40 &&
              offsetof(Inst, m) == 12 && offsetof(Inst, model) == 30 &&
              offsetof(Inst, area) == 36 && offsetof(Inst, ipl) == 38);
extern "C" uint64_t worldSectorInstances(const Inst*, unsigned, Inst*, const uint32_t*);

struct Sector {
	int16_t sx, sy;
	uint16_t count;
	uint8_t used, ipls;
	Inst* inst;
	int32_t c[3];             // bounding sphere of every instance + model radius, 1/16 m
	int32_t reach;
};

static_assert(sizeof(Sector) == 28 && offsetof(Sector, sx) == 0 &&
              offsetof(Sector, sy) == 2 && offsetof(Sector, count) == 4 && offsetof(Sector, used) == 6);
extern "C" uint64_t worldSectorNextRow(const uint32_t*, unsigned, unsigned, unsigned);
extern "C" uint32_t worldSectorRows(const Sector*, unsigned, const int*, uint32_t*);

struct TxdDir {
	int16_t txd;
	uint16_t count;
	uint32_t base, stamp;
	ds::TxdEntry* e;
};

struct Want { uint16_t model; int32_t key; };

static FILE* s_file;
static ds::WorldHeader s_hdr;
static ModelLite* s_models;
static ds::WorldTxd* s_txds;
static Slot* s_slots;
static TexEntry* s_tex;
static Sector s_sectors[WORLD_SECTOR_SLOTS];
static TxdDir s_dirs[4];
static uint32_t s_dirStamp;
static uint8_t s_lastDetailFilter = 0xFF;
static Want s_want[MAX_WANTS];
static int s_numWant;
static uint32_t s_frame;
// Streaming advances on skipped frames too. The submitted view stays on
// screen until the next draw, including its model and texture references.
static uint32_t s_lastDrawFrame;
static u32 s_renderedUs;
static bool s_groundFallback, s_steadyView, s_previousDraw;
static u8 s_blockedRequests;
static uint32_t s_listBytes, s_texVram;
static int s_centerX = -9999, s_centerY = -9999, s_windowR;
static bool s_windowDirty = true;
static bool s_nearDirty = true;      // a sector of the 3x3 block around the player is missing
static uint16_t s_exitFloor = NONE;
static int s_boost;                  // frames of raised streaming budget left (after suspend)
static int s_preloadStep;
static u32 s_preloadT0;
static Stats s_stats;
static int s_area;
static const Inst* s_door;
static float s_doorAngle;
static float s_doorX, s_doorY;
static int s_doorSign;

// Nearby HD geometry wins polygon RAM over distant LODs and large skyline
// models; last frame's drawn set gets a smaller bonus to suppress toggling.
struct Vis {
	const Inst* inst;
	enum : uint8_t { Retained = 1, Inside = 2, Scorched = 4 };
	// Bits 0..17 admission, 18..21 sort band, 29..31 flags.
	uint32_t rank;
};
static_assert(sizeof(Vis) == 8 && offsetof(Vis, rank) == 4 && WORLD_VISIBLE_MAX == 384);
extern "C" int worldAdmitVisible(Vis*, int, const Inst*, uint32_t);
extern "C" uint32_t worldVisibilityRank(int, int, int, unsigned);
extern "C" void worldSortVisible(Vis*, unsigned);
extern "C" int worldPolygonLimit(int budget, unsigned tris, unsigned flags, int margin);
static Vis* s_vis;
static int s_numVis;
static constexpr int MAX_GROUND_PATCHES = 12;
static const Inst* s_ground[MAX_GROUND_PATCHES];
static int s_numGround;

static inline int32_t iabs(int32_t v) { return v < 0 ? -v : v; }

static void freeSlot(Slot& s);
static int lruSlot();

bool ready() { return s_file && s_slots; }
const Stats& stats() { return s_stats; }

// The SCM table uses negative name indices. Resolve once while the loading
// job has the DWLD names in scratch, without retaining names during play.
static uint16_t s_scriptModels[512];
static uint16_t s_lightModels[6];
static constexpr const char* lightNames[]={
	"mtraffic1","mtraffic2","trafficlight1","cj_traffic_light4","cj_traffic_light5","cj_traffic_light3"
};
struct ScriptNames {
	char names[512][25];
	uint16_t buckets[1024];

	static unsigned hash(const char* name) {
		unsigned h = 0;
		while (*name) h = (h * 33 + (*name++ | 32)) & 1023;
		return h;
	}
	void load() {
		memset(buckets, 0, sizeof buckets);
		auto& vm = scm_host::vm();
		for (int i = 1; i < 512 && vm.usedObjectName(-i, names[i]); ++i) {
			if (!names[i][0]) continue;
			unsigned b = hash(names[i]);
			while (buckets[b]) b = (b+1) & 1023;
			buckets[b] = i;
		}
	}
	void bind(const char* name, uint16_t model) const {
		for (unsigned b = hash(name); buckets[b]; b = (b+1) & 1023)
			if (!strcasecmp(names[buckets[b]], name)) s_scriptModels[buckets[b]] = model;
	}
};

struct Prop {
	Inst in, collision;
	int renderRadius;
	bool visible, solid, drawLast, scorched;
};
static Prop s_props[scm::ObjectPool::Capacity];

bool readAt(uint32_t offset, void* dst, uint32_t bytes);

// One disk lookup on a miss. Keep just the recent positive IDs in RAM,
// since scripted props may be queried on every draw.
static FILE* s_ids;
static uint32_t s_idCount;
static ds::WorldId positiveModel(unsigned id) {
	if (!s_ids || id >= s_idCount) return {};
	struct CachedId { uint16_t id; ds::WorldId index; };
	static CachedId cache[16];
	auto& entry = cache[id % 16];
	if (entry.id == id) return entry.index;
	ds::WorldId index{};
	if (fseek(s_ids, sizeof(ds::WorldIdHeader) + id*sizeof index, SEEK_SET) ||
	    fread(&index,sizeof index,1,s_ids)!=1) return {};
	if (index.modelPlusOne > s_hdr.numModels) return {};
	if (index.modelPlusOne) {
		char name[25]{};
		if (!readAt(s_hdr.modelsOffset + (index.modelPlusOne-1)*sizeof(ds::WorldModel),name,24) ||
		    uint16_t(ds::fnv1a(name)) != index.nameHash) return {};
	}
	entry = {uint16_t(id),index};
	return entry.index;
}

bool scriptModelDefined(int model) {
	if (model <= 0) return scriptModel(model) >= 0;
	const auto entry = positiveModel(model);
	// For a loose IDE definition the second field holds its one-based name index.
	return entry.modelPlusOne || entry.nameHash;
}

// Models outside the placement table (default.ide and script-only names)
// have no DWLD geometry slot. Retain their native DMDL while requested.
struct LooseModel {
	uint8_t* data;
	Pack* pack;
	int id;
	uint32_t offset, bytes, done;
};
static LooseModel s_loose[4];
static constexpr int LOOSE_BASE = 65536;

static bool looseSource(int id, Pack*& pack, ds::PackEntry& entry) {
	char name[29]{};
	if (id < 0) {
		if (!scm_host::vm().usedObjectName(id,name)) return false;
	} else {
		const auto index = positiveModel(id);
		if (index.modelPlusOne || !index.nameHash) return false;
		const auto offset = sizeof(ds::WorldIdHeader)+s_idCount*sizeof index+(index.nameHash-1)*24;
		if (fseek(s_ids,offset,SEEK_SET) || fread(name,1,24,s_ids)!=24) return false;
	}
	if (!name[0]) return false;
	strcat(name,".dff");
	pack = &streaming::g_models;
	if (!pack->find(name,entry)) {
		pack = &streaming::g_interiors;
		if (!pack->find(name,entry)) return false;
	}
	return entry.size >= sizeof(ds::ModelHeader);
}

static int pinLoose(int id) {
	Pack* pack;
	ds::PackEntry entry{};
	if (!looseSource(id,pack,entry)) return scm::Host::ModelMissing;
	for (unsigned i=0; i<std::size(s_loose); ++i) {
		auto& m = s_loose[i];
		if (m.data) continue;
		auto* data = (uint8_t*)mem::alloc(entry.size,mem::TAG_MODEL);
		if (!data) return scm::Host::ModelBusy;
		m = {data,pack,id,entry.offset,entry.size,0};
		return LOOSE_BASE+i;
	}
	return scm::Host::ModelBusy;
}

static int pollLoose(LooseModel& m) {
	if (!m.data) return -1;
	if (m.done == m.bytes) return 1;
	const auto n = std::min<uint32_t>(2048,m.bytes-m.done);
	if (!m.pack->read(m.offset+m.done,m.data+m.done,n)) return -1;
	m.done += n;
	const auto* h = reinterpret_cast<const ds::ModelHeader*>(m.data);
	if (h->magic != DS_FOURCC('D','M','D','L') || h->version != 2) return -1;
	return m.done == m.bytes;
}

// Pins store DWLD indices plus one. A slot can move during an area reset.
static uint16_t s_pins[16];
int pinModel(int model) {
	if (!ready()) return scm::Host::ModelBusy;
	const int index = scriptModel(model);
	if (index < 0) return pinLoose(model);
	for (auto& pin : s_pins) if (!pin) { pin=index+1; return index; }
	return -1;
}
void unpinModel(int index) {
	if (index >= LOOSE_BASE) {
		auto& m = s_loose[index-LOOSE_BASE];
		mem::free(m.data);
		m = {};
		return;
	}
	for (auto& pin : s_pins) if (pin == index+1) { pin=0; return; }
}
int pinnedState(int index) {
	if (index >= LOOSE_BASE) return pollLoose(s_loose[index-LOOSE_BASE]);
	if (!ready() || (unsigned)index >= s_hdr.numModels) return -1;
	const int slot = s_models[index].slotIndex();
	if (slot == NONE) return 0;
	auto& s = s_slots[slot];
	if (s.state == SLOT_FAILED) return -1;
	s.lastUse = s_frame;
	return s.state == SLOT_READY;
}

int scriptModel(int model) {
	if (model > 0) return int(positiveModel(model).modelPlusOne)-1;
	if (model >= 0 || model <= -512) return -1;
	const auto index = s_scriptModels[-model];
	return index < s_hdr.numModels ? index : -1;
}

static void invalidateGeometry();
static bool s_movingGates;
static const scm::Garage* shutter(const Instance& in) {
	if (!(s_models[in.model].detail & GARAGE_DOOR)) return nullptr;
	const auto& bays=scm_host::garages();
	// Temple's IPL spans the entire building. Its shutter is closer to
	// the neighbouring spray shop than to its own building centre.
	if (abs((in.pos[0]>>9)-8331)<12 && abs((in.pos[1]>>9)+8207)<12)
		for (int i=0;i<bays.count;++i) if (bays.entries[i].named("BODLAWN")) return &bays.entries[i];
	return bays.doorAt(in.pos[0] >> 9,in.pos[1] >> 9,in.pos[2] >> 9);
}
static bool replacedGate(const Instance& in) {
	if (s_movingGates && (in.model==s_scriptModels[24] || in.model==s_scriptModels[25])) return true;
	const auto* g=shutter(in);
	return g && g->lift >= scm::Garage::Travel*3/4;
}

void syncObjects() {
	const bool gates=scm_host::vm().events.pairThread>=0;
	static uint64_t clear, doors;
	const auto& bays=scm_host::garages();
	const bool doorsChanged = clear!=bays.clear || doors!=bays.doors;
	clear=bays.clear;
	doors=bays.doors;
	if (doorsChanged || gates!=s_movingGates) {
		s_movingGates=gates;
		invalidateGeometry();
		col::invalidateObjects();
	}
	auto& objects = scm_host::host().objects;
	for (int i = 0; i < scm::ObjectPool::Capacity; ++i) {
		auto& o = objects.slots[i];
		auto& p = s_props[i];
		// Static shops keep their sector mesh. Moving gate leaves replace it.
		const bool gate = o.model==-24 || o.model==-25;
		const int model = o.used && (!o.mapOwner || gate) ? scriptModel(o.model) : -1;
		const bool active = model >= 0 && o.health && (o.area == s_area || o.area == 13);
		const bool solid = active && scm_host::objectSolid(i+1);
		if (solid != p.solid || (solid && o.dirty)) col::invalidateObjects();
		p.visible = active && o.visible;
		p.drawLast = o.drawLast;
		p.scorched = o.scorched;
		if (active && (o.lod || o.detail)) {
			const int other = o.lod ? o.lod : o.detail;
			const auto* pair = objects.get(other);
			const int linked = pair ? scriptModel(pair->model) : -1;
			if (linked >= 0 && pair->visible && pair->health && (pair->area == s_area || pair->area == 13)) {
				const auto& hd = o.lod ? o : *pair;
				const float dx = hd.pos[0]-player::g.x, dy = hd.pos[1]-player::g.y;
				const int range = std::max(20,(int)s_models[o.lod ? model : linked].drawDist);
				const bool preferHD = dx*dx+dy*dy < range*range;
				const int slot = s_models[linked].slotIndex();
				if (preferHD != (o.lod != 0) && slot != NONE && s_slots[slot].state == SLOT_READY)
					p.visible = false;
			}
		}
		p.solid = solid;
		if (!active || !o.dirty) continue;
		o.dirty = false;
		auto& in = p.in;
		in.model = model;
		in.linkedModel = NONE;
		// COL uses the transpose as the inverse and needs a unit basis.
		const float scale = o.removal ? o.scale * o.removal / scm::Object::RemovalMs : o.scale;
		p.renderRadius = int(s_models[model].radius * 16 * scale + .5f);
		scm::ObjectPose animated;
		if (o.anim.end) scm_host::objectPose(i, o, animated);
		const scm::ObjectPose& pose = o.anim.end ? animated : static_cast<const scm::ObjectPose&>(o);
		in.area = o.area;
		for (int k = 0; k < 3; ++k) {
			in.pos[k] = (int32_t)(pose.pos[k] * 4096);
			in.m[k*3] = (int16_t)(pose.basis[k][0] * 4096);
			in.m[k*3+1] = (int16_t)(pose.basis[k][2] * 4096);
			in.m[k*3+2] = (int16_t)(-pose.basis[k][1] * 4096);
		}
		p.collision = in;
		if (scale != 1.f) for (auto& component : in.m)
			component = (int16_t)std::clamp(component * scale, -32767.f, 32767.f);
	}
}

#ifdef SANOPENDREAS_SCMOBJECTTEST
bool objectReady(int h) {
	if (!scm_host::host().objects.get(h) || !s_props[h-1].visible) return false;
	const int slot = s_models[s_props[h-1].in.model].slotIndex();
	return slot != NONE && s_slots[slot].state == SLOT_READY;
}
#endif

int sectors(SectorView* out, int max) {
	int n = 0;
	for (const Sector& sc : s_sectors) {
		if (!sc.used || !sc.count || n >= max) continue;
		out[n++] = { sc.inst, sc.count, { sc.c[0], sc.c[1], sc.c[2] }, sc.reach };
	}
	for (const auto& p : s_props) {
		if (!p.solid || n >= max) continue;
		const auto& in = p.collision;
		out[n++] = { &in, 1, { in.pos[0] >> 8, in.pos[1] >> 8, in.pos[2] >> 8 },
		             s_models[in.model].radius * 16, uint16_t(&p - s_props + 1) };
	}
	return n;
}

bool readAt(uint32_t offset, void* dst, uint32_t bytes) {
	return s_file && !fseek(s_file, (long)offset, SEEK_SET) && fread(dst, 1, bytes, s_file) == bytes;
}

bool scriptBounds(int model, float* box) {
	const int index = scriptModel(model);
	if (index < 0 || !s_hdr.colOffset) return false;
	ds::WorldColIndex entry{};
	ds::WorldCol col{};
	if (!readAt(s_hdr.colOffset + index*sizeof entry, &entry, sizeof entry) ||
	    !entry.offset || entry.size < sizeof col || !readAt(entry.offset, &col, sizeof col)) return false;
	for (int i=0; i<3; ++i) {
		box[i] = col.bmin[i]/128.f;
		box[i+3] = col.bmax[i]/128.f;
	}
	return true;
}

uint32_t colOffset() { return s_file ? s_hdr.colOffset : 0; }
bool sectorsPending() { return s_windowDirty; }
bool nearSectorsPending() { return s_nearDirty; }
int numModels() { return s_file ? s_hdr.numModels : 0; }

uint8_t detailFilter() {
	return (dbg::opts.worldWires ? 0 : DETAIL_WIRES) |
	       (dbg::opts.worldClutter ? 0 : DETAIL_CLUTTER) |
	       (dbg::opts.worldPoles ? 0 : DETAIL_POLES);
}

bool detailVisible(int model) {
	return !s_models || model < 0 || model >= s_hdr.numModels ||
	       !(s_models[model].detail & detailFilter());
}

// ----------------------------------------------------------------------------
// Textures (CTxdStore-lite): one entry per (txd, texture name), refcounted by
// the models that use it, LRU-evicted once unreferenced.
// ----------------------------------------------------------------------------
#ifdef SANOPENDREAS_PREDICTTEST
u32 textureHits, textureReuses, textureEvictions, textureRetries, textureFailures;
u32 textureUploadTotal, textureUploadPeak;
#endif
// Skip empty upload windows without reading every texture slot.
static u32 s_stageBytes;
static constexpr unsigned UPLOAD_WORDS = (WORLD_TEX_ENTRIES + 31) / 32;
static uint32_t s_staged[UPLOAD_WORDS];
static constexpr uint32_t uploadBit(unsigned index) { return 0x80000000u >> (index & 31); }

static void releaseStaging(TexEntry& t) {
	const unsigned index = &t - s_tex;
	s_staged[index >> 5] &= ~uploadBit(index);
	s_stageBytes -= t.size;
	mem::free(t.staging);
	t.staging = nullptr;
}
static constexpr u32 STAGE_BYTES = 32 * 1024;
#ifdef SANOPENDREAS_ASMTEST
bool textureStateValid() {
	u32 staged = 0, vram = 0;
	for (unsigned i = 0; i < WORLD_TEX_ENTRIES; ++i) {
		const TexEntry& t = s_tex[i];
		if (bool(s_staged[i >> 5] & uploadBit(i)) != (t.state == TEX_STAGED)) return false;
		if (t.state == TEX_READY) {
			if (!t.t) return false;
			vram += t.t->vramBytes;
		} else if (t.state == TEX_STAGED) {
			if (!t.staging) return false;
			staged += t.size;
		} else if (t.staging) return false;
	}
	return staged == s_stageBytes && vram == s_texVram;
}
#endif

static void freeTex(TexEntry& t) {
	if (t.state == TEX_STAGED) {
		releaseStaging(t);
	} else if (t.state == TEX_READY) {
#ifdef SANOPENDREAS_PREDICTTEST
		++textureEvictions;
#endif
		s_texVram -= t.t->vramBytes;
		tex::unload(t.t);
	}
	t = {};
	t.staging = nullptr;
}

static void releaseTex(uint16_t i) {
	if (i == NONE) return;
	TexEntry& t = s_tex[i];
	if (t.refs && --t.refs == 0) {
		t.lastUse = s_frame;
		if (t.state == TEX_QUEUED || t.state == TEX_STAGED || t.state == TEX_FAILED) freeTex(t);
	}
}

// Oldest unreferenced texture (READY), or -1.
static int lruTex() {
	return worldTextureLru(s_tex, WORLD_TEX_ENTRIES);
}

bool evictTexture() {
	const int v = s_tex ? lruTex() : -1;
	if (v < 0) return false;
	freeTex(s_tex[v]);
	return true;
}

static int freeTexIndex() {
	return textureStateIndex(&s_tex[0].state, WORLD_TEX_ENTRIES, sizeof(TexEntry), TEX_FREE);
}

static int newTexEntry() {
	if (int slot = freeTexIndex(); slot >= 0) return slot;
	int v = lruTex();
	if (v < 0) {
		const int slot = lruSlot();
		if (slot >= 0) freeSlot(s_slots[slot]);
		if (int slot = freeTexIndex(); slot >= 0) return slot;
		v = lruTex();
	}
	if (v >= 0) freeTex(s_tex[v]);
	return v;
}

static const TxdDir* txdDir(int txd) {
	TxdDir* victim = &s_dirs[0];
	for (TxdDir& d : s_dirs) {
		if (d.e && d.txd == txd) {
			d.stamp = ++s_dirStamp;
			return &d;
		}
		if (!d.e || (victim->e && d.stamp < victim->stamp)) victim = &d;
	}
	char name[32];
	snprintf(name, sizeof name, "%s.txd", s_txds[txd].name);
	ds::PackEntry pe;
	ds::TxdHeader th;
	Pack& pack = s_txds[txd].pad ? streaming::g_interiors : streaming::g_models;
	if (!pack.find(name, pe) || !pack.read(pe.offset, &th, sizeof th) ||
	    th.magic != DS_FOURCC('D', 'T', 'X', 'D'))
		return nullptr;
	ds::TxdEntry* e = (ds::TxdEntry*)mem::alloc(sizeof(ds::TxdEntry) * (th.count ? th.count : 1), mem::TAG_WORLD);
	if (!e) return nullptr;
	if (!pack.read(pe.offset + sizeof th, e, sizeof(ds::TxdEntry) * th.count)) {
		mem::free(e);
		return nullptr;
	}
	mem::free(victim->e);
	*victim = { (int16_t)txd, th.count, pe.offset, ++s_dirStamp, e };
	return victim;
}

// Finds (or starts reading) texture `name` in the model's TXD or its txdp
// parents. The DTEX is staged in RAM; vblank() uploads it.
static uint16_t requestTex(int txd, const char* name, uint32_t h) {
	for (int t = txd, depth = 0; t >= 0 && t < s_hdr.numTxds && depth < 4; t = s_txds[t].parent, depth++) {
		const int cached = worldTextureIndex(s_tex, WORLD_TEX_ENTRIES, t, h);
		if (cached >= 0) {
#ifdef SANOPENDREAS_PREDICTTEST
			++textureHits;
			textureReuses += !s_tex[cached].refs;
#endif
			s_tex[cached].refs++;
			return (uint16_t)cached;
		}
		const TxdDir* d = txdDir(t);
		if (!d) continue;
		const int k = textureDirectoryIndex(d->e, d->count, name);
		if (k >= 0) {
			const int i = newTexEntry();
			if (i < 0) return TEX_BUSY;
			TexEntry& te = s_tex[i];
			te = {};
			te.nameHash = h;
			te.txd = (uint16_t)t;
			te.refs = 1;
			te.staging = nullptr;
			te.state = TEX_QUEUED;
			te.offset = d->base + d->e[k].offset;
			te.size = d->e[k].size;
			return (uint16_t)i;
		}
	}
	return NONE;
}

void vblank() {
	if (!s_tex || !s_stageBytes) {
#ifdef SANOPENDREAS_DEBUG
		s_stats.uploadUs = 0;
#endif
		return;
	}
#ifdef SANOPENDREAS_DEBUG
	const u32 uploadT0 = timing::ticks();
#endif
	u32 spent = 0;
	unsigned start = 0;
	while (s_stageBytes && spent < UPLOAD_BYTES) {
		const int i = worldNextUpload(s_staged, UPLOAD_WORDS, start);
		if (i < 0) break;
		start = i + 1;
		TexEntry& te = s_tex[i];
		if (!video::textureUploadWindow()) break;
		const ds::TexHeader* h = (const ds::TexHeader*)te.staging;
		const u32 bytes = h->texelBytes + h->numColors * 2u;
		if (spent && bytes > UPLOAD_BYTES - spent) break;
		while (bytes <= WORLD_TEX_VRAM && s_texVram + bytes > WORLD_TEX_VRAM) {
			const int v = lruTex();
			if (v < 0) break;
			freeTex(s_tex[v]);
			if (!video::textureUploadWindow()) break;
		}
		if (!video::textureUploadWindow()) break;
		tex::Texture* t = tex::load(h, tex::GROUP_WORLD);
		while (!t && bytes <= WORLD_TEX_VRAM && video::textureUploadWindow()) {
			const int v = lruTex();
			if (v < 0) break;
			freeTex(s_tex[v]);
			if (!video::textureUploadWindow()) break;
#ifdef SANOPENDREAS_PREDICTTEST
			++textureRetries;
#endif
			t = tex::load(h, tex::GROUP_WORLD);
		}
		if (!t && bytes <= WORLD_TEX_VRAM && s_frame - te.lastUse < 20) {
			if (video::textureUploadWindow()) {
				const int v = lruSlot();
				if (v >= 0) freeSlot(s_slots[v]);
			}
			break;
		}
		const bool paletted = h->numColors != 0;   // h dies with the staging buffer
		releaseStaging(te);
		spent += bytes;
		s_stats.uploads++;
		if (!t) {
#ifdef SANOPENDREAS_PREDICTTEST
			++textureFailures;
#endif
			te.state = TEX_FAILED;
			continue;
		}
		te.t = t;
		te.state = TEX_READY;
		te.lastUse = s_frame;
		s_texVram += t->vramBytes;
		// the lists set the texture registers themselves
		glBindTexture(0, t->id);
		te.param = glGetTexParameter() | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T;
		int pal = -1;
		if (paletted) glGetColorTableParameterEXT(0, GL_COLOR_TABLE_FORMAT_EXT, &pal);
		te.hasPal = pal >= 0;
		te.pal = pal < 0 ? 0 : (uint32_t)pal;
	}
	if (spent) glBindTexture(0, 0);
#ifdef SANOPENDREAS_DEBUG
	s_stats.uploadUs = timing::usSince(uploadT0);
#ifdef SANOPENDREAS_PREDICTTEST
	textureUploadTotal += s_stats.uploadUs;
	textureUploadPeak = std::max(textureUploadPeak, s_stats.uploadUs);
#endif
#endif
}

// ----------------------------------------------------------------------------
// Model slots (CStreaming::RequestModel / CModelInfo, reduced)
// ----------------------------------------------------------------------------
// Only one compiler can own the tail of SCRATCH. Texture references stay
// pinned by the loading slot until the list is committed or cancelled.
using gx::ListBlock;
struct CompileJob {
	u32 words{}, copied{}, evictions{};
	ListBlock* tail{};
	Slot* owner{};
	int atom{}, vertex{}, material{};
	int frameIndex = -1;
	s32 frame[12]{};
	bool translate{};
	uint32_t index{}, tris{}, numIdx{}, numMats{};
	s32 lo[3] = { INT_MAX, INT_MAX, INT_MAX }, hi[3] = { INT_MIN, INT_MIN, INT_MIN };
	bool triangles{}, heap{}, chunked{};
	// GX state survives material boundaries, compiler yields and DMA blocks.
	uint8_t lastAlpha{};
	u32 lastCol = UINT32_MAX;
	const TexEntry* lastTexture{};
	u32* buf{};
	gx::ListBuilder dl{nullptr, 0};
	gx::VertexState previous;
};
static CompileJob job;

static void cancelCompile() {
	if (job.heap) mem::free(job.buf);
	else if (job.buf) mem::releaseScratchTail(job.buf);
	job = CompileJob{};
}

static Slot* scratchSource;

static void releaseSource(Slot& s) {
	mdl::free(s.view);
	if (scratchSource == &s) {
		mem::releaseScratchTail(s.blob);
		scratchSource = nullptr;
	} else mem::free(s.blob);
	s.view = nullptr;
	s.blob = nullptr;
}

// A fragmented heap may fit the list but not in a single allocation.
// Each block carries a next pointer before the usual GX word count.
static void freeBlocks(ListBlock* b) {
	while (b) {
		ListBlock* next = b->next;
		if (s_area != 14 || !radar::releaseSceneTile(b)) mem::free(b);
		b = next;
	}
}

extern "C" void gxSubmitWorld(const u32*, unsigned, volatile u32*, u32);
static_assert(sizeof(ListBlock) == 4 && offsetof(ListBlock, next) == 0);

// Even a partial list belongs to its loading slot and counts against the cap.
static void releaseList(Slot& s) {
	if (s.segmented) freeBlocks(reinterpret_cast<ListBlock*>(s.list));
	else mem::free(s.list);
	s_listBytes -= s.listBytes;
	s.listBytes = 0;
	s.list = nullptr;
	s.segmented = false;
}

static void freeSlot(Slot& s) {
	if (job.owner == &s) cancelCompile();
	if (s.state == SLOT_READY) s_stats.evictions++;
	for (int i = 0; i < s.numTex; i++) releaseTex(s.tex[i]);
	releaseList(s);
	releaseSource(s);
	if (s.model < s_hdr.numModels) s_models[s.model].slot = EVICTED;
	s = {};
}

// Oldest stale slot outside the last submitted view, breaking ties by distance.
static int lruSlot() {
	return worldEvictionSlot(s_slots, WORLD_MODEL_SLOTS, s_frame, s_lastDrawFrame, s_steadyView);
}

// A full heap must not stall sector, texture or model reads forever.
// Retry from stale slots only and share the eviction cap across all reads.
static constexpr int MAX_READ_EVICTIONS = 3;
static int s_readEvictions;
static void* streamAlloc(size_t bytes, mem::Tag tag) {
	void* p = mem::alloc(bytes, tag);
	while (!p && s_readEvictions < MAX_READ_EVICTIONS) {
		const int victim = lruSlot();
		if (victim < 0) break;
		freeSlot(s_slots[victim]);
		++s_readEvictions;
		p = mem::alloc(bytes, tag);
	}
	return p;
}

// A failed source allocation used to restart the same lookup every frame.
// Let other requests through while the heap is fragmented, with a bounded
// retry even if the largest block does not change.
struct DeferredRead { uint32_t frame, bytes; uint16_t model; };
static DeferredRead s_deferred[MAX_WANTS];

// Optional DGXL companion. Keep the index on disk, just like WorldModel.
// Invalid records disable new lookups without closing a file still used by
// other in-flight reads. A subsequent request uses the original DMDL.
static FILE* gxFile;
static u32 gxBytes;

static void openGx() {
	gxFile = fopen("game:/data/world.dgx", "rb");
	if (!gxFile) return;
	ds::GxHeader h;
	if (fread(&h, sizeof h, 1, gxFile) != 1 || h.magic != ds::GX_MAGIC ||
	    h.version != ds::GX_VERSION || h.models != s_hdr.numModels ||
	    h.bytes < sizeof h + h.models * sizeof(ds::GxEntry) ||
	    fseek(gxFile, 0, SEEK_END) || ftell(gxFile) != long(h.bytes)) {
		fclose(gxFile);
		gxFile = nullptr;
		return;
	}
	gxBytes = h.bytes;
	fs::initLookupCache(gxFile, 4096);
}

static bool readGx(u32 offset, void* dst, u32 bytes) {
	return !fseek(gxFile, offset, SEEK_SET) && fread(dst, 1, bytes, gxFile) == bytes;
}

static void rejectGx(Slot& s) {
#ifdef SANOPENDREAS_DEBUG
	++s_stats.bakedRejected;
#endif
	gxBytes = 0;
	freeSlot(s);
}

struct ModelSource {
	u32 offset, size;
	uint16_t txd;
	bool interior, baked;
	Pack& pack() const { return interior ? streaming::g_interiors : streaming::g_models; }
};

static bool findSource(uint16_t model, ModelSource& source, bool allowGx = true) {
	ds::WorldModel wm;
	if (!readAt(s_hdr.modelsOffset + model * sizeof wm, &wm, sizeof wm)) return false;
	char name[32];
	source.interior = (wm.flags & 0x80000000u) != 0;
	source.baked = false;
	if (allowGx && gxBytes && !source.interior) {
		ds::GxEntry e;
		memcpy(name, wm.name, 24);
		name[24] = 0;
		if (readGx(sizeof(ds::GxHeader) + model * sizeof e, &e, sizeof e) &&
		    e.bytes && e.bytes <= ds::GX_MAX_BYTES && !(e.bytes & 3) && !(e.offset & 3) &&
		    e.offset >= sizeof(ds::GxHeader) + s_hdr.numModels * sizeof e &&
		    e.offset <= gxBytes && e.bytes <= gxBytes - e.offset &&
		    e.txd == wm.txd && e.nameHash == ds::fnv1a(name)) {
			source = {e.offset, e.bytes, e.txd, false, true};
			return true;
		}
	}
	snprintf(name, sizeof name, "%.24s.dff", wm.name);
	ds::PackEntry pe;
	if (!source.pack().find(name, pe)) {
		hud::log("\x1b[33mworld: %s missing\x1b[39m", name);
		return false;
	}
	source.offset = pe.offset;
	source.size = pe.size;
	source.txd = wm.txd;
	return true;
}

// A single read-ahead buffer borrows the scratch tail until a visible
// model or the GX builder needs it. It never allocates a model slot.
struct Prediction {
	ModelSource source;
	uint8_t* data;
	u32 frame, bytes;
	int dx, dy;
	uint16_t model;
};
static Prediction ahead;
// The draw scan precedes the physics update. Use the last completed step.
static int leadDx, leadDy;
static struct { float x, y; int frames; } sceneHint;

void requestScene(float x, float y, float heading) {
	if (!isfinite(x) || !isfinite(y) || !isfinite(heading)) return;
	const float rad = heading * 0.01745329252f;
	sceneHint = { x - 32.f * sinf(rad), y + 32.f * cosf(rad), 24 };
}
#ifdef SANOPENDREAS_PREDICTTEST
bool disablePrediction;
bool legacyLod;
// Keep the actual LOD instances so coverage is measured after polygon culling.
static const Inst* lodProbe[WORLD_VISIBLE_MAX];
static int probeCount;
uint32_t roadSamples, roadGaps, roadMissing;
uint32_t lodSamples, lodMissing, lodGaps, lodDraws, lodOverflow;
#else
static constexpr bool legacyLod = false;
#endif

static void dropPrediction() {
	if (ahead.data) mem::releaseScratchTail(ahead.data);
	ahead = {};
}

bool scriptModelAvailable(int model, bool resident) {
	if (!ready()) return false;
	const int index = scriptModel(model);
	if (index < 0) {
		for (const auto& m : s_loose)
			if (m.data && m.id==model) return !resident || m.done==m.bytes;
		if (resident) return false;
		Pack* pack;
		ds::PackEntry entry{};
		return looseSource(model,pack,entry);
	}
	const int slot = s_models[index].slotIndex();
	if (slot != NONE && s_slots[slot].state == SLOT_READY) return true;
	ModelSource source{};
	return !resident && findSource(index, source);
}

static bool startLoad(uint16_t model, int32_t priority) {
	// Keep all eight requests distinct even when model IDs share low bits.
	// Reuse an empty entry first, then the oldest failed allocation.
	DeferredRead* entry = s_deferred;
	for (DeferredRead& r : s_deferred) {
		if (r.bytes && r.model == model) { entry = &r; break; }
		if (!r.bytes || (entry->bytes && s_frame - r.frame > s_frame - entry->frame)) entry = &r;
	}
	DeferredRead& retry = *entry;
	const bool hit = ahead.data && ahead.model == model;
	if (!hit && priority >= 0 && retry.bytes && retry.model == model && s_frame - retry.frame < 8 &&
	    mem::stats(mem::REGION_STREAM).largestFree < retry.bytes) return false;
	int si = worldFreeSlot(s_slots, WORLD_MODEL_SLOTS);
	if (si < 0 && (si = lruSlot()) >= 0) freeSlot(s_slots[si]);
	if (si < 0) return false;
	Slot& s = s_slots[si];
	s = {};
	s.model = model;
	s.failure = {0, false};
	s.state = SLOT_FAILED;
	s.lastUse = s_frame;
	s.priority = priority;
	s_stats.loads++;
	if (s_models[model].slot != NEVER_LOADED) s_stats.reloads++;
	s_models[model].slot = si;

	ModelSource source{};
	if (hit) {
		source = ahead.source;
		s.blob = ahead.data;
		scratchSource = &s;
	} else {
		if (!findSource(model, source)) return true;
		// Keep a short-lived road source out of the fragmented model heap.
		if ((priority < 0 || source.baked) && !scratchSource && !ahead.data && !job.buf && source.size <= 24 * 1024) {
			s.blob = mem::reserveScratchTail(source.size);
			if (s.blob) scratchSource = &s;
		}
		// A raw mesh may fit a smaller hole than its expanded list.
		if (!s.blob && source.baked) {
			s.blob = mem::alloc(source.size, mem::TAG_MODEL);
			if (!s.blob && !findSource(model, source, false)) return true;
		}
		if (!s.blob) s.blob = priority < 64 * 16 ? streamAlloc(source.size, mem::TAG_MODEL)
		                                       : mem::alloc(source.size, mem::TAG_MODEL);
	}
	if (!s.blob) {
		retry = { s_frame, source.size, model };
		freeSlot(s);
		return false;
	}
	if (retry.model == model) retry.bytes = 0;
	s.baked = source.baked;
	s.read = {source.offset, source.size, 0, source.txd, source.interior};
	if (hit) {
		s.read.done = ahead.bytes;
#ifdef SANOPENDREAS_ASMTEST
		++s_stats.predictedUsed;
		s_stats.predictedReady += ahead.bytes == source.size;
		s_stats.predictedBytes += ahead.bytes;
#endif
		ahead = {}; // ownership passes to the slot until releaseSource
	}
	s.state = SLOT_READING;
	return true;
}

extern "C" uint32_t worldGxChecksum(const uint32_t*, unsigned, uint32_t seed);
extern "C" bool worldExpandGx(u32* dst, const u32* dictionary, unsigned words, unsigned unique);

static bool stageGx(Slot& s) {
	const auto* raw = static_cast<const u32*>(s.blob);
	const unsigned words = s.read.size / 4;
	if (words <= sizeof(ds::GxModel)/4 || worldGxChecksum(raw, words-1, ds::GX_MAGIC ^ s.model) != raw[words-1]) {
		rejectGx(s);
		return false;
	}
	const auto* m = static_cast<const ds::GxModel*>(s.blob);
	const auto* textures = reinterpret_cast<const ds::GxTexture*>(m+1);
	const unsigned group = ds::gxGroup(m->unique);
	const unsigned indices = (m->words + group - 1) / group;
	if (m->textures > MAX_MODEL_TEX || !m->triangles || m->scale > 16 ||
	    !m->unique || m->unique > m->words || m->words > ds::GX_MAX_BYTES/4 ||
	    (m->unique+indices+1)*4 + sizeof(*m) + m->textures*sizeof(*textures) +
	    m->patches*sizeof(ds::GxPatch) != s.read.size) {
		rejectGx(s);
		return false;
	}
	for (unsigned i = 0; i < m->textures; ++i) {
		const auto& t = textures[i];
		if (t.name[31] || !t.name[0]) { rejectGx(s); return false; }
		const uint16_t id = requestTex(s.read.txd, t.name, textureHash(t.name));
		if (id == TEX_BUSY) { freeSlot(s); return false; }
		s.tex[s.numTex++] = id;
	}
	s.state = SLOT_LOADING;
	return true;
}

// Expand into the final allocation when possible. A fragmented heap can
// use the existing scratch builder and segmented DMA commit path instead.
static bool prepareGx(Slot& s) {
	const auto* m = static_cast<const ds::GxModel*>(s.blob);
	const auto* textures = reinterpret_cast<const ds::GxTexture*>(m+1);
	const auto* patches = reinterpret_cast<const ds::GxPatch*>(textures + m->textures);
	const auto* dictionary = reinterpret_cast<const u32*>(patches + m->patches);
	const u32 bytes = m->words * 4;
	if (s_listBytes + bytes <= WORLD_LIST_BYTES) {
		job.buf = (u32*)mem::alloc(bytes, mem::TAG_MODEL);
		job.heap = job.buf != nullptr;
	}
	if (!job.buf) job.buf = (u32*)mem::reserveScratchTail(bytes);
	if (!job.buf) return false;
	auto* list = job.buf;
	if (!worldExpandGx(list, dictionary, m->words, m->unique) || list[0] != unsigned(m->words-1)) return false;
	for (unsigned i = 0; i < m->patches; ++i) {
		const auto& p = patches[i];
		if (!p.word || p.word > list[0] || p.texture >= s.numTex || p.palette > 1) return false;
		const uint16_t id = s.tex[p.texture];
		if (id == NONE || s_tex[id].state != TEX_READY) continue;
		const auto& t = s_tex[id];
		if (t.t->w != textures[p.texture].width || t.t->h != textures[p.texture].height) return false;
		list[p.word] = p.palette ? t.pal : t.param;
	}
	memcpy(s.bounds.center, m->center, sizeof m->center);
	s.bounds.radius = m->radius;
	s.hingeDoor = m->hinge;
	s.scaleExp = m->scale;
	job.tris = m->triangles;
	job.words = list[0]+1;
	releaseSource(s);
	if (job.heap) {
		s.list = list;
		s.listBytes = bytes;
		s_listBytes += bytes;
		gx::flushList(list);
		job.buf = nullptr;
		job.copied = job.words;
	}
	return true;
}

static bool finishRead(Slot& s) {
	if (s.baked) return stageGx(s);
	s.view = mdl::load(s.blob);
	if (!s.view) {
		freeSlot(s);
		return false;
	}
	for (int g = 0; g < s.view->numGeoms; g++) {
		const mdl::Geometry& geo = s.view->geoms[g];
		for (int mi = 0; mi < geo.h->numMaterials; mi++) {
			const char* tn = geo.mats[mi].texture;
			if (!tn[0] || s.read.txd == NONE || s.numTex >= MAX_MODEL_TEX) continue;
			const uint32_t h = textureHash(tn);
			if (!worldMaterial(s_tex, s.tex, s.numTex, h, 0)) {
				const uint16_t ti = requestTex(s.read.txd, tn, h);
				if (ti == TEX_BUSY) {
					freeSlot(s);
					return false;
				}
				s.tex[s.numTex++] = ti;
			}
		}
	}
	s.bounds = {};
	s.state = SLOT_LOADING;
	return true;
}

static inline u16 mul15(u16 a, u16 b) {
	// 31 * (n + 1) >> 5 == n for every 5-bit channel.
	if (b == 0x7FFF) return a & 0x7FFF;
	if (a == 0x7FFF) return b & 0x7FFF;
	auto ch = [&](int sh) { return (u16)(((((a >> sh) & 31) * (((b >> sh) & 31) + 1)) >> 5) << sh); };
	return ch(0) | ch(5) | ch(10);
}

// DMDL UV pairs are word-aligned. Fold the 12.4 conversion into the
// high product: (raw * size * 2^ue) >> 8, with no 32-bit intermediate wrap.
static inline void scaleUV(const int16_t uv[2], s32 scaleU, s32 scaleV, s32& u, s32& v) {
	u = ((int64_t)uv[0] * scaleU) >> 16;
	v = ((int64_t)uv[1] * scaleV) >> 16;
}

#ifdef SANOPENDREAS_ASMTEST
static inline s32 posAt(const mdl::Geometry& g, int v, int k) {
	const int pe = g.h->posExp;
	return g.h->offset[k] + (pe >= 0 ? (s32)g.pos[v][k] * (1 << pe) : (s32)g.pos[v][k] >> -pe);
}

#endif

static bool translationOnly(const s32 mat[12]) {
	return mat[0] == 4096 && mat[4] == 4096 && mat[8] == 4096 &&
	       !(mat[1] | mat[2] | mat[3] | mat[5] | mat[6] | mat[7]);
}

// DFF row vectors compose local * parent. The first product with the
// identity is exact, so copy the local frame and only multiply ancestors.
static void frameMatrix(const mdl::Model& m, int frame, s32 out[12]) {
	if (frame < 0 || frame >= m.numFrames) {
		for (int k = 0; k < 12; ++k) out[k] = k < 9 && k % 4 == 0 ? 4096 : 0;
		return;
	}
	const mdl::Frame& local = m.frames[frame];
	for (int k = 0; k < 9; ++k) out[k] = local.rot[k];
	memcpy(out + 9, local.pos, sizeof local.pos);
	frame = local.parent;
	for (int depth = 1; frame >= 0 && frame < m.numFrames && depth < m.numFrames; ++depth) {
		const mdl::Frame& parent = m.frames[frame];
		worldCompose(out, parent.rot, parent.pos);
		frame = parent.parent;
	}
}

// The model stays pinned until the job completes or is cancelled. Reuse
// the transform on a yield, across shared frames and on single-frame meshes.
static __attribute__((noinline)) const s32* compileFrame(const mdl::Model& model, int index) {
	if (index != job.frameIndex) {
		frameMatrix(model, index, job.frame);
		job.translate = translationOnly(job.frame);
		job.frameIndex = index;
	}
	return job.frame;
}

// Share the decoded vertex across all three axes and both GX compiler passes.
static_assert(offsetof(ds::GeometryHeader, posExp) == 9 && offsetof(ds::GeometryHeader, offset) == 12);
static inline void atomicPos(const mdl::Geometry& g, int v, const s32 mat[12], bool translate, s32 out[3]) {
	worldPosition(g.pos[v], g.h, mat, out, translate);
}

#ifdef SANOPENDREAS_ASMTEST
static __attribute__((noinline)) void referenceFrameMatrix(const mdl::Model& m, int frame, s32 out[12]) {
	for (int k = 0; k < 12; k++) out[k] = k < 9 && k % 4 == 0 ? 4096 : 0;
	for (int depth = 0; frame >= 0 && frame < m.numFrames && depth < m.numFrames; depth++) {
		const mdl::Frame& f = m.frames[frame];
		s32 next[12];
		for (int r = 0; r < 3; r++)
			for (int c = 0; c < 3; c++) {
				int64_t sum = 0;
				for (int k = 0; k < 3; k++) sum += (int64_t)out[r * 3 + k] * f.rot[k * 3 + c];
				next[r * 3 + c] = (s32)(sum >> 12);
			}
		for (int c = 0; c < 3; c++) {
			int64_t sum = 0;
			for (int k = 0; k < 3; k++) sum += (int64_t)out[9 + k] * f.rot[k * 3 + c];
			next[9 + c] = (s32)(sum >> 12) + f.pos[c];
		}
		memcpy(out, next, sizeof next);
		frame = f.parent;
	}
}

static void materialTest(FILE* out) {
	unsigned colours = 0, coords = 0;
	for (int a = 0; a < 32; ++a)
		for (int b = 0; b < 32; ++b) {
			const u16 c = (a * (b + 1)) >> 5;
			colours += mul15(a * 1057, b * 1057) != c * 1057;
		}
	for (int exp = 0; exp <= 12; ++exp)
		for (int size = 8; size <= 1024; size *= 2)
			for (int n : {-32768, -1234, -1, 0, 1, 1234, 32767}) {
				alignas(4) const int16_t uv[] = {(int16_t)n, (int16_t)(-1 - n)};
				const int h = 8192 / size;
				s32 u, v;
				scaleUV(uv, size << (8 + exp), h << (8 + exp), u, v);
				coords += u != ((int64_t)uv[0] * (size << exp) >> 8);
				coords += v != ((int64_t)uv[1] * (h << exp) >> 8);
			}
	fprintf(out, "RGB555 errors=%u/1024 UV errors=%u/1456\n", colours, coords);
}

static void prelitTest(FILE* out) {
	unsigned errors = 0, cases = 0;
	// Exercise each header position, all coordinate reuse cases, a
	// changing colour and exact/short buffers. Leave a canary after cap.
	for (int prefix = 0; prefix < 4; ++prefix)
	for (int mask = 0; mask < 32; ++mask)
	for (u32 cap = 1; cap <= 12; ++cap) {
		u32 ref[13]{}, test[13]{};
		test[cap] = 0xDEADBEEF;
		gx::ListBuilder old(ref, cap), fast(test, cap);
		for (int i = 0; i < prefix; ++i) {
			old.cmd(gx::CMD_COLOR, i);
			fast.cmd(gx::CMD_COLOR, i);
		}
		gx::VertexState state{{gx::VertexState::xy(1, 2), 3}};
		const s32 x = mask & 1 ? 1 : -7, y = mask & 2 ? 2 : 19, z = mask & 4 ? 3 : -11;
		const u32 colour = mask & 8 ? 23 : 17;
		u32 last = 17;
		if (mask & 16) old.cmd(gx::CMD_TEXCOORD, 0x12345678);
		if (last != colour) {
			old.cmd(gx::CMD_DIF_AMB, colour << 16);
			old.cmd(gx::CMD_NORMAL, 0x1FFu << 10);
		}
		const u32 xy = (u16)x | ((u32)(u16)y << 16);
		if (z == 3) old.cmd(gx::CMD_VTX_XY, xy);
		else if (y == 2) old.cmd(gx::CMD_VTX_XZ, (u16)x | ((u32)(u16)z << 16));
		else if (x == 1) old.cmd(gx::CMD_VTX_YZ, (u16)y | ((u32)(u16)z << 16));
		else old.cmd(gx::CMD_VTX_DIFF, ((x-1) & 1023u) | (((y-2) & 1023u) << 10) | (((z-3) & 1023u) << 20));
		state.emitPrelit(fast, x, y, z, mask & 16, 0x12345678, colour, last);
		const u32 n = old.finish();
		errors += fast.finish() != n || test[cap] != 0xDEADBEEF ||
		          (n && (last != colour || memcmp(ref, test, n * sizeof(u32))));
		++cases;
	}
	fprintf(out, "prelit errors=%u/%u\n", errors, cases);
}

// 16 connected triangles per part, 18 distinct vertices and 30 reuses.
// Include cache initialization and the final GX packing in both timings.
template<bool vehicle, bool cached>
static __attribute__((noinline)) u32 cacheBatch(const int16_t (*pos)[3], const ds::GeometryHeader& h,
                                                const s32* matrix, u32* buffer) {
	gx::ListBuilder dl(buffer, 320);
	gx::VertexState state{};
	u32 last = ~0u;
	auto cache = [&]() {
		if constexpr (cached)
			return gx::VertexCache<vehicle ? 32 : 128>(state, pos, &h, 2, vehicle ? nullptr : matrix, true);
		else
			return nullptr;
	}();
	uint16_t tags[128];
	int16_t xyz[128][3];
	if constexpr (!vehicle && !cached) memset(tags, 0xff, sizeof tags);
	for (int i = 0; i < 48; ++i) {
		const int v = i/3 + i%3;
		if constexpr (cached) {
			cache.emit(dl, v, true, i, v, vehicle ? nullptr : &last);
		} else if constexpr (vehicle) {
			s32 p[3];
			vehiclePosition(pos[v], &h, 2, p);
			state.emitNormal(dl, p[0], p[1], p[2], true, i, v);
		} else {
			const unsigned key = v & 127;
			if (tags[key] != v) {
				s32 p[3];
				worldPosition(pos[v], &h, matrix, p, 1);
				for (int k = 0; k < 3; ++k) xyz[key][k] = p[k] >> 2;
				tags[key] = v;
			}
			state.emitPrelit(dl, xyz[key][0], xyz[key][1], xyz[key][2], true, i, v, last);
		}
	}
	return dl.finish();
}

static void cacheTiming(FILE* out) {
	ds::GeometryHeader h{};
	int16_t pos[18][3];
	for (int i = 0; i < 18; ++i)
		for (int k = 0; k < 3; ++k) pos[i][k] = (i-9)*(k+11);
	const s32 matrix[] = {4096,0,0,0,4096,0,0,0,4096,12,-36,45};
	const auto run = {cacheBatch<true,false>, cacheBatch<true,true>, cacheBatch<false,false>, cacheBatch<false,true>};
	u32 buffer[320], us[4], hash[4];
	int n = 0;
	for (auto fn : run) {
		u32 words = 0, best = ~0u;
		for (int pass = 0; pass < 4; ++pass) {
			const u32 t = timing::ticks();
			for (int i = 0; i < 8; ++i) words = fn(pos, h, matrix, buffer);
			best = std::min(best, timing::usSince(t));
		}
		us[n] = best;
		hash[n] = words;
		for (unsigned i = 0; i < words; ++i) hash[n] = hash[n]*33 + buffer[i];
		++n;
	}
	fprintf(out, "cacheUs car=%lu/%lu world=%lu/%lu match=%d\n", us[0],us[1],us[2],us[3],
	        hash[0] && hash[0] == hash[1] && hash[2] && hash[2] == hash[3]);
}

// Compare the exact same vertices and frame chains independently of streaming.
static void compilerTiming(FILE* out, const mdl::Model& model) {
	u32 buffer[128], matrixUs[2]{}, vertexUs[2]{};
	s32 mat[12];
	volatile u32 checksum = 0;
	for (int fast = 0; fast < 2; ++fast) {
		auto transform = fast ? frameMatrix : referenceFrameMatrix;
		u32 t = timing::ticks();
		for (int i = 0; i < 128; ++i) {
			transform(model, i & 3, mat);
			checksum += mat[i % 12];
		}
		matrixUs[fast] = timing::usSince(t);
		t = timing::ticks();
		for (int batch = 0; batch < 16; ++batch) {
			gx::ListBuilder dl(buffer, 128);
			gx::VertexState state{};
			u32 last = ~0u;
			for (int i = 0; i < 16; ++i) {
				const u32 colour = i >> 1;
				if (fast) state.emitPrelit(dl, i, -i, i >> 2, true, i, colour, last);
				else {
					dl.cmd(gx::CMD_TEXCOORD, i);
					if (colour != last) {
						dl.cmd(gx::CMD_DIF_AMB, colour << 16);
						dl.cmd(gx::CMD_NORMAL, 0x1FFu << 10);
						last = colour;
					}
					state.emit(dl, i, -i, i >> 2);
				}
			}
			checksum += dl.finish();
		}
		vertexUs[fast] = timing::usSince(t);
	}
	fprintf(out, "matrixUs=%lu/%lu vertexUs=%lu/%lu sum=%lu\n",
	        matrixUs[0], matrixUs[1], vertexUs[0], vertexUs[1], checksum);
}

// Compare the same 9x9 set against the resident pool, including row setup.
template<bool Fast>
__attribute__((noipa)) static unsigned sectorProbe(const int* origin) {
	uint32_t rows[32]{};
	if (Fast) worldSectorRows(s_sectors, WORLD_SECTOR_SLOTS, origin, rows);
	unsigned hash = 0;
	for (int y = 0; y < 9; ++y) {
		for (int x = 0; x < 9; ++x) {
			bool found = false;
			if (Fast) found = (rows[y] >> x) & 1;
			else for (const Sector& sc : s_sectors) {
				if (sc.used && sc.sx == origin[0]+x && sc.sy == origin[1]+y) { found = true; break; }
			}
			hash = hash * 33 + found;
		}
	}
	return hash;
}

template<bool Fast>
__attribute__((noipa)) static unsigned uploadProbe(const TexEntry* table, const uint32_t* bits) {
	unsigned start = 0, hash = 0;
	for (int k = 0; k < 2; ++k) {
		if (Fast) start = worldNextUpload(bits, UPLOAD_WORDS, start);
		else while (start < WORLD_TEX_ENTRIES && table[start].state != TEX_STAGED) ++start;
		hash = hash * 33 + start++;
	}
	return hash;
}

static void streamLookupTiming(FILE* out) {
	const int origin[] = {s_centerX - 4, s_centerY - 4};
	mem::Scratch scratch;
	auto* table = (TexEntry*)scratch.alloc(sizeof(TexEntry)*WORLD_TEX_ENTRIES);
	if (!table) return;
	memset(table, 0, sizeof(TexEntry)*WORLD_TEX_ENTRIES);
	uint32_t bits[UPLOAD_WORDS]{};
	for (unsigned index : {WORLD_TEX_ENTRIES/3, WORLD_TEX_ENTRIES-1}) {
		table[index].state = TEX_STAGED;
		bits[index >> 5] |= uploadBit(index);
	}
	for (bool sectors : {true,false}) {
		u32 ticks[2] = {~0u,~0u};
		unsigned ref[2]{};
		for (int fast = 0; fast < 2; ++fast) {
			auto scan = fast ? sectorProbe<true> : sectorProbe<false>;
			auto next = fast ? uploadProbe<true> : uploadProbe<false>;
			for (int n = 0; n < 8; ++n) {
				const u32 t = timing::ticks();
				ref[fast] = sectors ? scan(origin) : next(table, bits);
				ticks[fast] = std::min(ticks[fast], u32(timing::ticks() - t));
			}
		}
		fprintf(out, "%s ticks=%lu/%lu match=%d\n", sectors ? "sectors81" : "uploads2",
		        ticks[0], ticks[1], ref[0] == ref[1]);
	}
}

void atomicPosTest(FILE* out) {
	streamLookupTiming(out);
	materialTest(out);
	prelitTest(out);
	ds::GeometryHeader h{};
	int16_t p[1][3];
	mdl::Geometry geo{};
	geo.h = &h;
	geo.pos = p;
	uint32_t seed = 47;
	auto sample = [&]() { seed = seed * 1664525u + 1013904223u; return (int16_t)(seed >> 16); };
	unsigned errors = 0;
	for (int i = 0; i < 1024; ++i) {
		s32 mat[12] = {4096, 0, 0, 0, 4096, 0, 0, 0, 4096};
		if (i & 1)
			for (int k = 0; k < 9; ++k) mat[k] = sample();
		h.posExp = (i / 2) % 17 - 6;
		for (int k = 0; k < 3; ++k) {
			p[0][k] = sample();
			h.offset[k] = sample();
			mat[9 + k] = sample();
		}
		s32 xyz[3];
		atomicPos(geo, 0, mat, translationOnly(mat), xyz);
		for (int k = 0; k < 3; ++k) {
			int64_t sum = 0;
			for (int j = 0; j < 3; ++j) sum += (int64_t)posAt(geo, 0, j) * mat[j * 3 + k];
			errors += xyz[k] != (s32)(sum >> 12) + mat[9 + k];
		}
	}
	fprintf(out, "worldXYZ errors=%u/3072\n", errors);
	mdl::Frame frames[4]{};
	mdl::Model model{};
	model.frames = frames;
	model.numFrames = 4;
	errors = 0;
	for (int i = 0; i < 256; ++i) {
		for (int k = 0; k < 4; ++k) {
			frames[k].parent = k ? k - 1 : (i & 1 ? -1 : 3);
			for (auto& value : frames[k].rot) value = sample() >> 3;
			for (auto& value : frames[k].pos) value = (s32)sample() * 64;
		}
		s32 ref[12], result[12];
		const int frame = i % 5;
		referenceFrameMatrix(model, frame, ref);
		frameMatrix(model, frame, result);
		errors += memcmp(ref, result, sizeof ref) != 0;
	}
	fprintf(out, "frameMatrix errors=%u/256\n", errors);
	compilerTiming(out, model);
	cacheTiming(out);
}
#endif

// DMDL -> one packed GX list for the whole model. World lighting without a
// per-vertex CPU pass: each vertex colour (prelit * material colour) is sent
// as the AMBIENT material colour followed by a constant NORMAL; with diffuse,
// specular and emission at 0 the GE outputs ambient * light0 colour, and
// light0 = timecycle world light is set once per frame. DIF_AMB + NORMAL are
// only emitted when the colour changes. Texture registers are baked in
// (repeat on), so the textures must stay put while the list lives.
enum class Build { Pending, Done, Failed };

static Build failCompile(Slot& s, int reason, u32 bytes) {
	s.failure = {reason == 2 ? UINT_MAX : bytes, true};
#ifdef SANOPENDREAS_DEBUG
	s_stats.compileFailModel = s.model;
	s_stats.compileFailReason = reason;
	s_stats.compileFailBytes = bytes;
#endif
	return Build::Failed;
}

extern "C" void worldRotatedBounds(const int16_t (*)[3], const ds::GeometryHeader*, const s32*,
                                   unsigned, s32*, s32*);

// Translation preserves order. Decode only the two extrema per axis.
static void translatedBounds(const mdl::Geometry& geo, int first, int count, const s32* mat) {
	s32 mn[3], mx[3];
	modelBounds16(geo.pos + first, count, mn, mx);
	const int e = geo.h->posExp;
	for (int k = 0; k < 3; ++k) {
		const s32 offset = geo.h->offset[k] + mat[9+k];
		const s32 low = offset + (e >= 0 ? mn[k] * (1 << e) : mn[k] >> -e);
		const s32 high = offset + (e >= 0 ? mx[k] * (1 << e) : mx[k] >> -e);
		job.lo[k] = std::min(job.lo[k], low);
		job.hi[k] = std::max(job.hi[k], high);
	}
}

// Large airport shells exceed scratch and cannot coexist with a second
// full-size staging list in the DS heap. Build one FIFO block at a time.
static constexpr u32 CHUNK_WORDS = 2047;
static Build prepareList(Slot& s, u32 start, u32 budget) {
	const mdl::Model* m = s.view;
	auto& lo = job.lo;
	auto& hi = job.hi;
	for (int& a = job.atom; a < m->numAtomics; ++a) {
		const ds::ModelAtomic& atom = m->atomics[a];
		if (atom.geometry >= m->numGeoms) continue;
		const mdl::Geometry& geo = m->geoms[atom.geometry];
		const s32* mat = compileFrame(*m, atom.frame);
		const bool translate = job.translate;
		for (int& v = job.vertex; v < geo.h->numVerts;) {
			const int count = std::min(64, geo.h->numVerts - v);
			if (translate) translatedBounds(geo, v, count, mat);
			else worldRotatedBounds(geo.pos + v, geo.h, mat, count, lo, hi);
			v += count;
			if (!(v & 63) && timing::usSince(start) >= budget) return Build::Pending;
		}
		job.vertex = 0;
		job.numIdx += geo.h->numIndices;
		job.numMats += geo.h->numMaterials;
		if (a + 1 < m->numAtomics && timing::usSince(start) >= budget) {
			++a;
			return Build::Pending;
		}
	}
	s32 maxAbs = 1;
	s32 half[3] = {};
	for (int k = 0; k < 3; k++)
		if (lo[k] <= hi[k]) {
			maxAbs = std::max(maxAbs, std::max(iabs(lo[k]), iabs(hi[k])));
			s.bounds.center[k] = lo[k] + (hi[k] - lo[k]) / 2;
			half[k] = (hi[k] - lo[k] + 511) >> 9;
		}
	s.hingeDoor = lo[0] <= hi[0] && lo[1] <= hi[1] &&
	              hi[0] - lo[0] > 2048 && hi[1] - lo[1] < 2048 &&
	              (iabs(lo[0]) < 1024 || iabs(hi[0]) < 1024);
	s.bounds.radius = (int32_t)sqrt32(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]) + 32;
	int e = 0;
	while ((maxAbs >> e) > 32767) e++;
	s.scaleExp = (int8_t)e;
	u32 cap = job.numIdx * 6 + job.numMats * 8 + 8;
	if (s_area == 14 && cap > SCRATCH_BYTES / sizeof(u32)) {
		job.chunked = true;
		s.segmented = true;
		cap = CHUNK_WORDS;
	}
	job.buf = (u32*)mem::reserveScratchTail(cap * 4);
	if (!job.buf && ahead.data) {
		dropPrediction();
		job.buf = (u32*)mem::reserveScratchTail(cap * 4);
	}
	if (!job.buf) {
		job.buf = (u32*)mem::alloc(cap * 4, mem::TAG_MODEL);
		job.heap = true;
		if (!job.buf) return failCompile(s, 1, cap * 4);
	}
	job.atom = 0;
	job.dl = gx::ListBuilder(job.buf, cap);
	job.dl.cmd(gx::CMD_SPE_EMI, 0);
	return Build::Done;
}

// Copy one DMA block at a time. Each segment replaces the builder's
// length word with its own, while contiguous lists keep the original.
static bool appendBlock(Slot& s) {
	u32 count = std::min<u32>(job.words - job.copied, job.chunked ? CHUNK_WORDS - 1 : 1022);
	unsigned capacity = 0;
	void* tile = job.chunked && cutscene::originalReady() ? radar::borrowSceneTile(capacity) : nullptr;
	if (tile) count = std::min<u32>(count, (capacity - sizeof(ListBlock)) / sizeof(u32) - 1);
	for (;;) {
		const u32 size = sizeof(ListBlock) + (count + 1) * sizeof(u32);
		if (s_listBytes + size <= WORLD_LIST_BYTES) {
			auto* block = tile ? new (tile) ListBlock{} : (ListBlock*)mem::alloc(size, mem::TAG_MODEL);
			if (block) {
				block->next = nullptr;
				if (job.tail) job.tail->next = block;
				else s.list = reinterpret_cast<u32*>(block);
				job.tail = block;
				s.listBytes += size;
				s_listBytes += size;
				block->words()[0] = count;
				memcpy(block->words() + 1, job.buf + job.copied, count * sizeof(u32));
				gx::flushList(block->words());
				job.copied += count;
				return true;
			}
		}
		if (count <= 254) {
			if (tile) radar::releaseSceneTile(tile);
			return false;
		}
		count = (count - 2) / 2;
	}
}

// Finish between faces. NOP padding preserves the current GX state and
// the next block can continue the same primitive and vertex history.
static bool flushChunk(Slot& s) {
	job.words = job.dl.finish();
	job.copied = 1;
	if (!job.words) return false;
	while (job.copied < job.words) if (!appendBlock(s)) return false;
	job.words = job.copied = 0;
	job.dl = gx::ListBuilder(job.buf, CHUNK_WORDS);
	return true;
}

#ifdef SANOPENDREAS_PREDICTTEST
uint32_t storePeak, storeCalls, storeYields, storeOverrun, storeFailures;
#endif
static Build commitList(Slot& s, u32 start, u32 budget) {
	if (!job.words) {
		job.words = job.dl.finish();
		if (!job.words) return failCompile(s, 2, (job.numIdx * 6 + job.numMats * 8 + 8) * 4);
		// Release the source once, before trying a contiguous allocation.
		releaseSource(s);
	}
	const u32 bytes = job.words * sizeof(u32);
	while (job.copied < job.words) {
		// Leave room for allocation and cache maintenance, scaled to the
		// next copy so a small tail can still finish in this frame.
		const u32 count = std::min<u32>(job.words - job.copied, 1024);
		const u32 reserveUs = 24 + (count * 3 >> 5);
		if (timing::usSince(start) + reserveUs >= budget) return Build::Pending;
		if (!s.list && s_listBytes + bytes <= WORLD_LIST_BYTES) {
			s.list = (u32*)mem::alloc(bytes, mem::TAG_MODEL);
			if (s.list) {
				s.listBytes = bytes;
				s_listBytes += bytes;
			} else if (bytes > 1024) {
				s.segmented = true;
				job.copied = 1;
			}
		}
		if (s.segmented) {
			if (appendBlock(s)) continue;
			releaseList(s);
			job.tail = nullptr;
			job.copied = 0;
		} else if (s.list) {
			u32* dst = s.list + job.copied;
			memcpy(dst, job.buf + job.copied, count * sizeof(u32));
			DC_FlushRange(dst, count * sizeof(u32));
			job.copied += count;
			continue;
		}
		if (job.evictions == 2 || bytes > WORLD_LIST_BYTES) return failCompile(s, 3, bytes);
		const int v = lruSlot();
		if (v < 0) return failCompile(s, 3, bytes);
		freeSlot(s_slots[v]);
		++job.evictions;
	}
	s.tris = (uint16_t)std::min<uint32_t>(job.tris, 65535);
	return Build::Done;
}

static __attribute__((noinline)) Build storeList(Slot& s, u32 start, u32 budget) {
#ifdef SANOPENDREAS_PREDICTTEST
	const u32 before = timing::ticks();
	const u32 spent = timing::usSince(start);
#endif
	const Build result = commitList(s, start, budget);
#ifdef SANOPENDREAS_PREDICTTEST
	const u32 elapsed = timing::usSince(before);
	storePeak = std::max(storePeak, elapsed);
	++storeCalls;
	storeYields += result == Build::Pending;
	storeFailures += result == Build::Failed;
	if (spent + elapsed > budget)
		storeOverrun = std::max(storeOverrun, spent + elapsed - std::max(spent, budget));
#endif
	return result;
}

// Yield after complete faces only. The builder retains even a partially
// filled GX command word. The vertex cache is local and can be regenerated.
static ITCM_CODE Build compile(Slot& s, u32 start, u32 budget) {
	if (!job.buf) {
		const Build result = prepareList(s, start, budget);
		if (result != Build::Done) return result;
		if (timing::usSince(start) >= budget) return Build::Pending;
	}
	const mdl::Model* m = s.view;
	auto& dl = job.dl;
	auto& tris = job.tris;
	const int e = s.scaleExp;
	int batch = 0;
	// prepareList chose e from the model extrema. Cache the final GX
	// coordinates, with UINT16_MAX reserved for an invalid vertex index.
	for (int& a = job.atom; a < m->numAtomics; ++a) {
		const ds::ModelAtomic& atom = m->atomics[a];
		if (atom.geometry >= m->numGeoms) continue;
		const mdl::Geometry& geo = m->geoms[atom.geometry];
		const s32* frame = compileFrame(*m, atom.frame);
		gx::VertexCache<128> cache(job.previous, geo.pos, geo.h, e, frame, job.translate);
		const int nv = geo.h->numVerts, ue = geo.h->uvExp;
		for (int& mi = job.material; mi < geo.h->numMaterials; ++mi) {
			const ds::GeometryMaterial& mat = geo.mats[mi];
			const TexEntry* te = nullptr;
			if (mat.texture[0]) {
				const uint32_t h = textureHash(mat.texture);
				te = static_cast<const TexEntry*>(worldMaterial(s_tex, s.tex, s.numTex, h, TEX_READY));
			}
			if (job.chunked && dl.words() + 8 > CHUNK_WORDS && !flushChunk(s))
				return failCompile(s, 3, s.listBytes + (CHUNK_WORDS + 1) * sizeof(u32));
			if (!job.index) {
				job.triangles = false;
				const int alpha = mat.alpha >= 248 ? 31 : (mat.alpha >> 3) | 1;
				const bool first = !job.lastAlpha;
				if (job.lastAlpha != alpha) {
					dl.cmd(gx::CMD_POLYGON_ATTR, POLY_ALPHA(alpha) | POLY_CULL_BACK | POLY_FOG | POLY_FORMAT_LIGHT0);
					job.lastAlpha = alpha;
				}
				if (first || job.lastTexture != te) {
					dl.cmd(gx::CMD_TEXIMAGE_PARAM, te ? te->param : 0);
					if (te && te->hasPal) dl.cmd(gx::CMD_PLTT_BASE, te->pal);
					job.lastTexture = te;
				}
			}
			bool& triangles = job.triangles;
			const bool uv = te && geo.uv;
			const int tw = te ? te->t->w : 0, th = te ? te->t->h : 0;
			// Converter exponents 0..12 and DS textures up to 1024 fit signed Q16.
			const int shift = std::clamp(ue, 0, 12) + 8;
			const s32 scaleU = tw << shift, scaleV = th << shift;
			u32& lastCol = job.lastCol;
			const uint32_t end = mat.firstIndex + mat.numIndices;
			for (uint32_t i = job.index ? job.index : mat.firstIndex; i + 2 < end; i += 3) {
				// Four vertices, BEGIN and packed command headers fit in 32 words.
				if (job.chunked && dl.words() + 32 > CHUNK_WORDS && !flushChunk(s))
					return failCompile(s, 3, s.listBytes + (CHUNK_WORDS + 1) * sizeof(u32));
				int vi[4];
				s32 tu[4] = {}, tv[4] = {};
				for (int k = 0; k < 3; k++) {
					vi[k] = geo.idx[i + k] < nv ? geo.idx[i + k] : 0;
				}
				// UVs tile a lot (roads): shift each triangle by whole repeats so
				// the 12.4 texcoords stay inside +-2048 texels
				s32 su = 0, sv = 0;
				if (uv) {
					const uint64_t minima = worldTriangleUV(geo.uv, vi, scaleU, scaleV, tu, tv);
					su = (s32)minima & -(tw * 16);
					sv = (s32)(minima >> 32) & -(th * 16);
				}
				int rotation = i + 5 < end ? worldStripPair(vi, geo.idx + i + 3, nv) : -1;
				if (rotation >= 0 && uv) {
					// Require the same repeat origin on both faces so
					// shared vertices retain exactly the same UVs.
					scaleUV(geo.uv[vi[3]], scaleU, scaleV, tu[3], tv[3]);
					const int b = (rotation + 1) % 3, c = (rotation + 2) % 3;
					const s32 u = std::min(tu[3], std::min(tu[b], tu[c]));
					const s32 v = std::min(tv[3], std::min(tv[b], tv[c]));
					if ((u32)(u - su) >= (u32)tw * 16 || (u32)(v - sv) >= (u32)th * 16) rotation = -1;
				}
				const bool pair = rotation >= 0;
				if (uv) worldPackUV(tu, tv, su, sv, pair ? 4 : 3);
				if (pair || !triangles) dl.cmd(gx::CMD_BEGIN_VTXS, pair ? GL_TRIANGLE_STRIP : GL_TRIANGLES);
				triangles = !pair;
				for (int j = 0; j < (pair ? 4 : 3); j++) {
					const int k = pair && j < 3 ? (rotation + j) % 3 : j;
					const int v = vi[k];
					const u32 texcoord = uv ? (u32)tu[k] : 0;
					const u16 prelit = geo.color ? geo.color[v] : 0x7FFF;
					const u16 c = mul15(prelit, mat.color);
					cache.emit(dl, v, uv, texcoord, c, &lastCol);
				}
				if (pair) {
					i += 3;
					++tris;
					// The third face starts on (c,d), the fourth on (e,d).
					// Stop at a batch boundary so a resumed job can start fresh.
					int a = vi[(rotation + 2) % 3], b = vi[3];
					for (int extra = 0; batch < 15 && i + 5 < end; ++extra) {
						if (job.chunked && dl.words() + 8 > CHUNK_WORDS) break;
						const int next = worldStripNext(geo.idx + i + 3, a, b, nv);
						if (next < 0) break;
						u32 coord = 0;
						if (uv) {
							const int face[] = { a, b, next };
							const uint64_t minima = worldTriangleUV(geo.uv, face, scaleU, scaleV, tu, tv);
							if (((s32)minima & -(tw * 16)) != su ||
							    ((s32)(minima >> 32) & -(th * 16)) != sv) break;
							worldPackUV(tu + 2, tv + 2, su, sv, 1);
							coord = tu[2];
						}
						const u16 col = geo.color ? geo.color[next] : 0x7FFF;
						cache.emit(dl, next, uv, coord, mul15(col, mat.color), &lastCol);
						if (extra & 1) b = next;
						else a = next;
						i += 3;
						++tris;
						++batch;
					}
				}
				++tris;
				if (++batch == 16) {
					batch = 0;
					if (timing::usSince(start) >= budget) {
						job.index = i + 3;
						return Build::Pending;
					}
				}
			}
			job.index = 0;
		}
		job.material = 0;
	}
	if (job.chunked) {
		if (!flushChunk(s)) return failCompile(s, 3, s.listBytes + (CHUNK_WORDS + 1) * sizeof(u32));
		s.tris = (uint16_t)std::min<uint32_t>(tris, 65535);
		return Build::Done;
	}
	return storeList(s, start, budget);
}

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_ASMTEST)
uint32_t slowestCompileUs, slowestModel, compileCount, compileFailures, compileSlices;
#endif

// LOADING -> READY once every texture is uploaded (or failed).
static bool finishLoad(Slot& s, u32 start, u32 budget) {
	if (job.owner && job.owner != &s) return false;
	if (worldTexturePending(s_tex, s.tex, s.numTex, TEX_STAGED) >= 0) return false;
	job.owner = &s;
#ifdef SANOPENDREAS_DEBUG
	const u32 compileT0 = timing::ticks();
#endif
	if (s.baked && !job.words && !prepareGx(s)) {
		if (!job.buf) freeSlot(s); // transient allocation pressure
		else rejectGx(s);
		return false;
	}
	const Build result = job.words ? storeList(s, start, budget) : compile(s, start, budget);
#ifdef SANOPENDREAS_DEBUG
	const u32 elapsed = timing::usSince(compileT0);
	s_stats.compileUs += elapsed;
#ifdef SANOPENDREAS_ASMTEST
	++compileSlices;
	if (result != Build::Pending) ++compileCount;
	if (result == Build::Failed) ++compileFailures;
	if (elapsed > slowestCompileUs) {
		slowestModel = s.model;
		slowestCompileUs = elapsed;
	}
#endif
#endif
	if (result == Build::Pending) return true;
	cancelCompile();
	releaseSource(s);
	if (result == Build::Failed) {
		releaseList(s);
		for (int k = 0; k < s.numTex; k++) releaseTex(s.tex[k]);
		s.numTex = 0;
		s.lastUse = s_frame;
		s.state = SLOT_FAILED;
		return false;
	}
#ifdef SANOPENDREAS_DEBUG
	if (s.baked) ++s_stats.bakedLists;
#endif
	s.state = SLOT_READY;
	return true;
}

// ----------------------------------------------------------------------------
// Sectors (CWorld sector window)
// ----------------------------------------------------------------------------
// Cached candidates contain pointers into the current sector window.
static bool s_viewValid;
#ifdef SANOPENDREAS_ASMTEST
uint32_t cacheInvalidations;
#endif
static void invalidateGeometry() {
#ifdef SANOPENDREAS_ASMTEST
	if (s_viewValid) ++cacheInvalidations;
#endif
	s_viewValid = false;
}

static void freeSector(Sector& sc) {
	invalidateGeometry();
	mem::free(sc.inst);
	sc = {};
}

// CIplStore. Mark even sectors with zero active placements, otherwise
// requesting an IPL in an already resident cell would leave it invisible.
static uint8_t s_iplActive, s_iplWanted, s_iplDeferred;
#ifdef SANOPENDREAS_SCMIPLTEST
int debugIplCount(int mask) {
	int count=0;
	for (const auto& sc : s_sectors)
		if (sc.used) for (int i=0; i<sc.count; ++i) count += (sc.inst[i].ipl & mask) != 0;
	return count;
}
#endif
// Identify a placement without retaining a pointer into a streamed sector.
struct PlacementEdit {
	int32_t pos[3];
	uint16_t original, current, area, ipl;
	bool disabled;
	bool matches(const Inst& in) const {
		return in.area==area && in.ipl==ipl && !memcmp(pos,in.pos,sizeof pos);
	}
};
static PlacementEdit s_edits[16];
static unsigned s_editCount;

// CObject::ObjectDamage. Bind DWLD indices once, without widening ModelLite.
struct PropType { uint16_t model, limit; };
static PropType s_propTypes[72];
static unsigned s_propCount;
static roadprops::Fallen s_fallen[16];
static unsigned s_fallenCount;
static uint32_t s_fallenMask;

static const roadprops::Fallen* fallen(const Instance& in) {
	if (!(s_fallenMask & (1u << (in.model & 31))) || in.area) return nullptr;
	for (unsigned i=0;i<s_fallenCount;++i)
		if (s_fallen[i].matches(in.model,in.pos)) return &s_fallen[i];
	return nullptr;
}

// Loose IPL props borrow one of eight simulated bodies. The placement
// remains the lookup key for rendering, collision and script queries.
struct LooseProp {
	int32_t pos[3], velocity[3]; // foot in Q12, speed in Q8
	int32_t floor;
	uint16_t angle;
	int16_t spin;
};
static LooseProp s_looseProps[8];
static uint8_t s_looseMask;

static void releaseMotion(roadprops::Fallen& f) {
	if (f.motion) s_looseMask &= ~(1u<<(f.motion-1));
	f.motion=0;
}

static void launch(roadprops::Fallen& f,const col::Near& n,const roadprops::Impact& hit) {
	const unsigned free=~s_looseMask & 255;
	if (!free) return;
	const int slot=__builtin_ctz(free);
	s_looseMask|=1u<<slot;
	f.motion=slot+1;
	auto& b=s_looseProps[slot];
	b={};
	b.pos[0]=n.pos[0]; b.pos[1]=n.pos[1];
	b.floor=b.pos[2]=n.lo[2]*32+64;
	const int speed=std::min(2560,int(math_backend::squareRoot64(
		int64_t(hit.vx)*hit.vx+int64_t(hit.vy)*hit.vy))*2);
	b.velocity[0]=(speed*f.x)>>12;
	b.velocity[1]=(speed*f.y)>>12;
	b.velocity[2]=384+speed/3;
	b.spin=240+speed/4;
}

#ifdef SANOPENDREAS_PROPTEST
bool loosePropMoved() {
	for (unsigned i=0;i<s_fallenCount;++i) if (s_fallen[i].motion) {
		const auto& b=s_looseProps[s_fallen[i].motion-1];
		if (b.angle && b.pos[2]>b.floor+256) return true;
	}
	return false;
}
#endif

void stepProps(unsigned steps) {
	if (!s_looseMask || !steps || s_area) return;
	steps=std::min(steps,6u);
	const auto now=timing::vblanks();
	for (unsigned i=0;i<s_fallenCount;++i) {
		auto& f=s_fallen[i];
		if (!f.motion) continue;
		if (now-f.start>=180) { releaseMotion(f); continue; }
		auto& b=s_looseProps[f.motion-1];
		if (!b.spin) continue;
		b.angle+=b.spin*steps;
		const int32_t from[]={b.pos[0]>>5,b.pos[1]>>5,b.pos[2]>>5};
		propIntegrate(b.pos,b.velocity,steps);
		const int32_t to[]={b.pos[0]>>5,b.pos[1]>>5,b.pos[2]>>5};
		col::HitCu h;
		if (col::castSegmentCu(from,to,h)) {
			for (int j=0;j<3;++j) b.pos[j]=h.p[j]*32+(h.n[j]>>6);
			if (h.n[2]>2662) b.floor=b.pos[2];
		} else {
			// The prop can leave the local COL window before it disappears.
			if (b.pos[2]>b.floor || b.velocity[2]>=0) continue;
			b.pos[2]=b.floor;
			h.n[0]=h.n[1]=0; h.n[2]=4096;
		}
		propBounce(b.velocity,h.n,h.n[2]>2662 ? 3328 : 3776);
		b.spin=b.spin*3/4;
		if (h.n[2]>2662 && abs(b.velocity[0])+abs(b.velocity[1])+abs(b.velocity[2])<64) {
			b.spin=0;
			b.angle=(b.angle+4096)&~8191;
		}
	}
}

static void clearDistantProps(int x, int y) {
	for (unsigned i=0; i<s_fallenCount;) {
		const auto& f=s_fallen[i];
		if (abs((f.pos[0]>>12)-x)<128 && abs((f.pos[1]>>12)-y)<128) { ++i; continue; }
		releaseMotion(s_fallen[i]);
		s_fallen[i]=s_fallen[--s_fallenCount];
		col::invalidateObjects();
	}
	s_fallenMask=0;
	for (unsigned i=0;i<s_fallenCount;++i) s_fallenMask |= 1u << (s_fallen[i].model & 31);
}

bool uproot(const col::Near& n, roadprops::Impact& hit, int dx, int dy, int dz) {
	if (s_area || s_fallenCount==std::size(s_fallen) || (!dx && !dy)) return false;
	unsigned i=0;
	while (i<s_propCount && s_propTypes[i].model<n.model) ++i;
	if (i==s_propCount || s_propTypes[i].model!=n.model) return false;
	const int limit=s_propTypes[i].limit;
	const int depth=math_backend::squareRoot32(dx*dx+dy*dy+dz*dz);
	if (!hit.breaks(limit,dx,dy,depth)) return false;
	for (unsigned j=0;j<s_editCount;++j)
		if (s_edits[j].current==n.model && !memcmp(s_edits[j].pos,n.pos,sizeof n.pos)) return false;
	for (unsigned j=0;j<s_fallenCount;++j)
		if (s_fallen[j].matches(n.model,n.pos)) return true;
	auto& f=s_fallen[s_fallenCount++];
	memcpy(f.pos,n.pos,sizeof f.pos);
	f.model=n.model;
	f.start=timing::vblanks();
	f.motion=0;
	const int speed=math_backend::squareRoot64(int64_t(hit.vx)*hit.vx+int64_t(hit.vy)*hit.vy);
	f.x=math_backend::divide32(hit.vx*4096,speed);
	f.y=math_backend::divide32(hit.vy*4096,speed);
	// Lamp meshes often have their origin over the roadway. The upright
	// support box locates the actual foot, several metres to the side.
	f.pivot[0]=f.pivot[1]=0;
	f.pivot[2]=(n.pos[2]>>5)-n.lo[2];
	const auto* boxes=col::internal::view(n.c).box;
	int tallest=0;
	for (unsigned k=0;k<n.c->numBoxes;++k) {
		const auto& b=boxes[k];
		const int height=b.max[2]-b.min[2];
		if (height<=tallest) continue;
		tallest=height;
		for (int j=0;j<2;++j)
			f.pivot[j]=-((n.r[j]*(b.min[0]+b.max[0])+n.r[j+3]*(b.min[1]+b.max[1]))>>13);
	}
	if (limit==100) launch(f,n,hit);
	s_fallenMask |= 1u << (n.model & 31);
	hit.resistance=std::max(hit.resistance,limit);
	return true;
}

static void tiltProp(Instance& in, const roadprops::Fallen& f, unsigned age) {
	const int t=std::min(age,36u);
	const auto* body=f.motion ? &s_looseProps[f.motion-1] : nullptr;
	const int angle=body ? body->angle : 8192*t*(t+12)/(36*48);
	const int cs=cosLerp(angle), sn=sinLerp(angle);
	for (int i=0;i<9;i+=3) {
		int x=in.m[i], y=-in.m[i+2], z=in.m[i+1];
		f.rotate(x,y,z,cs,sn);
		in.m[i]=x; in.m[i+1]=z; in.m[i+2]=-y;
	}
	if (body) {
		in.pos[0]=body->pos[0]; in.pos[1]=body->pos[1];
		in.pos[2]=body->pos[2]+f.pivot[2]*32;
		return;
	}
	int x=f.pivot[0],y=f.pivot[1],z=f.pivot[2];
	f.rotate(x,y,z,cs,sn);
	in.pos[0]+=(x-f.pivot[0])*32;
	in.pos[1]+=(y-f.pivot[1])*32;
	in.pos[2]+=(z-f.pivot[2])*32;
}



// CStreamedScripts object brains. Copy the placement, never retain a sector
// pointer across streaming updates. Use 1/128 m to square the 70 m range
// in 32 bits. Prefer the nearest owner within its own activation radius.
// CPedAttractorManager. Look up only loaded, visible placements. The caller
// copies the pose because sector pages can be released on the next tick.
int streetFurniture(int model,int task,float x,float y,float z,float radius,Instance& out) {
	if (!ready() || !(radius>0)) return 0;
	static constexpr int ids[]={1256,1280,1368,2942,2943,3067};
	// These IDE IDs are immutable for the lifetime of the world. Some share
	// a slot in positiveModel's direct-mapped cache, so resolve them once.
	static int cached[6];
	static bool indexed=false;
	if (!indexed) {
		for (int i=0;i<6;++i) cached[i]=scriptModel(ids[i]);
		indexed=true;
	}
	int indices[6],models[6],n=0;
	const int requested=model ? scriptModel(model) : -1;
	if (model && requested<0) return 0;
	for (int i=0;i<6;++i) {
		const int id=ids[i],index=cached[i];
		if (task && task!=(id<2900 ? 0x06B0 : 0x05C7)) continue;
		if (index<0 || (model && index!=requested)) continue;
		const int slot=s_models[index].slotIndex();
		if (slot==NONE || s_slots[slot].state!=SLOT_READY) continue;
		indices[n]=index; models[n++]=id;
	}
	if (!n) return 0;
	float best=radius*radius;
	int found=0;
	for (const auto& sc:s_sectors) if (sc.used) for (int i=0;i<sc.count;++i) {
		const auto& in=sc.inst[i];
		int k=0;
		while (k<n && in.model!=indices[k]) ++k;
		if (k==n || !visibleInArea(in.area,s_area) || !collisionEnabled(in)) continue;
		const float dx=in.pos[0]/4096.f-x,dy=in.pos[1]/4096.f-y,dz=in.pos[2]/4096.f-z;
		const float d=dx*dx+dy*dy+dz*dz;
		if (d<=best) { best=d; out=in; found=models[k]; }
	}
	return found;
}

int nearbyMapShop(float x, float y, float z, Instance& out, const scm::WorldEvents& events) {
	if (!ready()) return 0;
	const int px=int(x*128), py=int(y*128), pz=int(z*128);
	constexpr int range=70*128;
	int best=range*range, model=0, priority=INT_MIN;
	for (const auto& sc : s_sectors) {
		if (!sc.used) continue;
		for (int i=0; i<sc.count; ++i) {
			const auto& in=sc.inst[i];
			const int dx=(in.pos[0]>>5)-px, dy=(in.pos[1]>>5)-py, dz=(in.pos[2]>>5)-pz;
			if (abs(dx)>range || abs(dy)>range || abs(dz)>range) continue;
			const int d=dx*dx+dy*dy+dz*dz;
			if (d>range*range) continue;
			for (int j=14; j<=23; ++j) {
				if (in.model!=s_scriptModels[j]) continue;
				const auto* b=events.shop(-j,d*(1.f/16384));
				if (!b || b->priority<priority || (b->priority==priority && d>=best && model) ||
				    !collisionEnabled(in)) continue;
				priority=b->priority;
				best=d;
				model=-j;
				out=in;
				break;
			}
		}
	}
	return model;
}

static bool placementEnabled(const Instance& in) {
	if (fallen(in)) return false;
	for (unsigned i=0;i<s_editCount;++i) {
		const auto& e=s_edits[i];
		if (e.disabled && e.current==in.model && e.matches(in)) return false;
	}
	return true;
}

// CTheScripts object queries. Fallen placements survive a sector reload.
// 0716 must also consider intact placements closer than a damaged script prop.
int mapObjectState(int model,float x,float y,float z,float best,bool smashedOnly,int state) {
	if (!ready() || (!state && !s_fallenCount)) return state;
	const int id=scriptModel(model);
	if (id<0) return state;
	auto distance=[&](const int32_t* pos) {
		const float dx=x-pos[0]/4096.f,dy=y-pos[1]/4096.f,dz=z-pos[2]/4096.f;
		return dx*dx+dy*dy+dz*dz;
	};
	if (!s_area) for (unsigned i=0;i<s_fallenCount;++i) {
		const auto& f=s_fallen[i];
		if (f.model!=id) continue;
		const float d=distance(f.pos);
		if (d<=best) {
			state=scm::Host::Smashed | scm::Host::Damaged;
			best=d;
		}
	}
	if (smashedOnly || !state || best==0) return state;
	for (const auto& sc:s_sectors) if (sc.used) for (int i=0;i<sc.count;++i) {
		const auto& in=sc.inst[i];
		if (in.model==id && !(in.lodSwitch&0x8000) && visibleInArea(in.area,s_area) &&
		    distance(in.pos)<best && !replacedGate(in) && placementEnabled(in)) return 0;
	}
	return state;
}

bool collisionEnabled(const Instance& in) {
	return !replacedGate(in) && placementEnabled(in);
}

// CTrafficLights: local offsets to the signal heads, in eighths of a metre.
// Use the currently streamed IPLs, including poles whose meshes are pending.
int roadLights(RoadLight* lights,int capacity,float x,float y,float z) {
	if (!ready() || s_area || capacity<=0) return 0;
	static constexpr int8_t arm[]={-57,-88,-24,-26,1,-2};
	static constexpr int8_t height[]={21,20,24,44,23,35};
	const int px=int(x*8),py=int(y*8),pz=int(z*8);
	int n=0;
	for (const auto& sc:s_sectors) {
		if (!sc.used || abs(sc.c[0]-px*2)>sc.reach+96*16 || abs(sc.c[1]-py*2)>sc.reach+96*16) continue;
		for (int i=0;i<sc.count;++i) {
			const auto& in=sc.inst[i];
			int j=0;
			while (j<6 && in.model!=s_lightModels[j]) ++j;
			if (j==6 || in.area || !placementEnabled(in)) continue;
			const int lx=(in.pos[0]>>9)+((in.m[0]*arm[j])>>12);
			const int ly=(in.pos[1]>>9)-((in.m[2]*arm[j])>>12);
			const int lz=(in.pos[2]>>9)+height[j];
			if (abs(lz-pz)>16*8 || abs(lx-px)>96*8 || abs(ly-py)>96*8) continue;
			const auto slot=s_models[in.model].slotIndex();
			lights[n++]={int16_t(lx),int16_t(ly),int16_t(lz),uint8_t(abs(in.m[2])>abs(in.m[0])),
			             uint8_t(slot!=NONE && s_slots[slot].state==SLOT_READY)};
			if (n==capacity) return n;
		}
	}
	return n;
}

// Both leaves must be resident before replacing either static placement.
bool nearbyGates(float x,float y,float z,Instance (&out)[2]) {
	if (!ready() || s_area) return false;
	const int px=int(x*128), py=int(y*128), pz=int(z*128);
	constexpr int range=80*128;
	int found=0;
	for (const auto& sc:s_sectors) {
		if (!sc.used) continue;
		for (int i=0;i<sc.count;++i) {
			const auto& in=sc.inst[i];
			const int side=in.model==s_scriptModels[24] ? 0 : in.model==s_scriptModels[25] ? 1 : -1;
			if (side<0 || !placementEnabled(in)) continue;
			const int dx=(in.pos[0]>>5)-px,dy=(in.pos[1]>>5)-py,dz=(in.pos[2]>>5)-pz;
			if (abs(dx)>range || abs(dy)>range || abs(dz)>range || dx*dx+dy*dy+dz*dz>range*range) continue;
			out[side]=in;
			found|=1<<side;
			if (found==3) return true;
		}
	}
	return false;
}

bool editBuilding(float x,float y,float z,float radius,int from,int value,bool swap) {
	const int src=scriptModel(from),dst=swap ? scriptModel(value) : src;
	if (src<0 || dst<0 || !(radius>=0 && isfinite(radius))) return false;
	Inst* nearest=nullptr;
	float best=radius*radius;
	for (auto& sc:s_sectors) if (sc.used) for (int i=0;i<sc.count;++i) {
		auto& in=sc.inst[i];
		if (in.model!=src) continue;
		const float dx=x-in.pos[0]/4096.f,dy=y-in.pos[1]/4096.f,dz=z-in.pos[2]/4096.f;
		const float d=dx*dx+dy*dy+dz*dz;
		if (d<=best) { best=d; nearest=&in; }
	}
	if (!nearest) return false;
	unsigned i=0;
	while (i<s_editCount && !(s_edits[i].current==src && s_edits[i].matches(*nearest))) ++i;
	if (i==s_editCount) {
		if ((!swap && value) || (swap && src==dst)) return true;
		if (i>=sizeof s_edits/sizeof *s_edits) return true;
		auto& e=s_edits[s_editCount++];
		e={};
		memcpy(e.pos,nearest->pos,sizeof e.pos);
		e.area=nearest->area;
		e.ipl=nearest->ipl;
		e.original=e.current=src;
	}
	auto& e=s_edits[i];
	if (swap) nearest->model=e.current=dst;
	else e.disabled=!value;
	if (!e.disabled && e.current==e.original) e=s_edits[--s_editCount];
	invalidateGeometry();
	col::invalidateObjects();
	return true;
}

void resetIpls() {
	if (s_fallenCount) {
		s_looseMask=0;
		s_fallenCount=s_fallenMask=0;
		col::invalidateObjects();
	}
	if (s_editCount) {
		for (auto& sc:s_sectors) if (sc.used) for (int i=0;i<sc.count;++i) {
			auto& in=sc.inst[i];
			for (unsigned j=0;j<s_editCount;++j) {
				const auto& e=s_edits[j];
				if (in.model==e.current && e.matches(in)) { in.model=e.original; break; }
			}
		}
		invalidateGeometry();
		col::invalidateObjects();
		s_editCount=0;
	}
	// Native free roam skips the stock MAIN request for CRACK.
	s_iplWanted = 1;
	s_iplDeferred = 0;
}

void setIpl(const char* name, bool enable, bool discreet) {
	static const char* const names[] = {SCM_IPL_NAMES};
	for (int i=0; i<SCM_IPL_COUNT; ++i) {
		if (strcasecmp(names[i],name)) continue;
		const uint8_t bit = 1u << i;
		s_iplDeferred &= ~bit;
		if (enable) s_iplWanted |= bit;
		else if (discreet && (s_iplActive & bit)) s_iplDeferred |= bit;
		else s_iplWanted &= ~bit;
		return;
	}
}

static void updateIpls() {
	if (s_iplDeferred) {
		uint8_t resident = 0;
		for (const auto& sc : s_sectors) if (sc.used) resident |= sc.ipls;
		s_iplWanted &= ~(s_iplDeferred & ~resident);
		s_iplDeferred &= resident;
	}
	const uint8_t changed = s_iplActive ^ s_iplWanted;
	if (!changed) return;
	s_iplActive = s_iplWanted;
	for (auto& sc : s_sectors) {
		if (!sc.used || !(sc.ipls & changed)) continue;
		s_door = nullptr;
		freeSector(sc);
		s_windowDirty = s_nearDirty = true;
		col::invalidateObjects();
	}
}

static bool loadSector(int sx, int sy, uint32_t& totals) {
	Sector* sc = nullptr;
	for (Sector& c : s_sectors)
		if (!c.used) { sc = &c; break; }
	if (!sc) return false;
	ds::WorldSector ws;
	const long off = (long)(s_hdr.sectorsOffset + (sy * s_hdr.gridW + sx) * sizeof ws);
	if (fseek(s_file, off, SEEK_SET) || fread(&ws, sizeof ws, 1, s_file) != 1) return false;
	Inst* inst = nullptr;
	uint16_t count = 0;
	uint8_t ipls = 0;
	int32_t zs = 0;
	if (ws.count) {
		mem::Scratch scratch;
		Inst* source = (Inst*)scratch.alloc(sizeof(Inst) * ws.count);
		if (!source) return false;
		if (fseek(s_file, (long)(s_hdr.instancesOffset + ws.first * sizeof(Inst)), SEEK_SET) ||
		    fread(source, sizeof(Inst), ws.count, s_file) != ws.count) return false;
		const uint32_t config[] = {unsigned(s_area), s_iplActive, s_hdr.version == 6, s_hdr.numModels};
		const uint32_t summary = worldSectorInstances(source, ws.count, nullptr, config);
		count = uint16_t(summary);
		ipls = uint8_t(summary >> 16);
		if (count) {
			inst = (Inst*)streamAlloc(sizeof(Inst) * count, mem::TAG_WORLD);
			if (!inst) return false;
			zs = int32_t(worldSectorInstances(source, ws.count, inst, config) >> 32);
		}
		if (s_editCount) {
			for (int i = 0; i < count; ++i) {
				for (unsigned j = 0; j < s_editCount; ++j) {
					const auto& e = s_edits[j];
					if (inst[i].model == e.original && e.matches(inst[i])) { inst[i].model = e.current; break; }
				}
			}
		}
	}
	invalidateGeometry();
	*sc = { (int16_t)sx, (int16_t)sy, count, 1, ipls, inst, { 0, 0, 0 }, 0 };
	// sector sphere for the scan's early-out: centre = sector middle at the
	// mean height, reach = farthest instance surface
	const int size = s_hdr.sectorSize;
	totals += 1u + (uint32_t(count) << 16);
	sc->c[0] = (s_hdr.originX + sx * size + size / 2) * 16;
	sc->c[1] = (s_hdr.originY + sy * size + size / 2) * 16;
	sc->c[2] = count ? zs / count : 0;
	for (int i = 0; i < count; i++) {
		const int32_t dx = (inst[i].pos[0] >> 8) - sc->c[0], dy = (inst[i].pos[1] >> 8) - sc->c[1],
		              dz = (inst[i].pos[2] >> 8) - sc->c[2];
		const int32_t r = (int32_t)sqrt32(dx * dx + dy * dy + dz * dz) + s_models[inst[i].model].radius * 16;
		if (r > sc->reach) sc->reach = r;
	}
	return true;
}

static SceneSearch destination, collisionRequest;
static EntityCollisionSearch entityCollision;
static uint32_t nextTicket;
static uint8_t arrivalFrames;
static void clearView(const SceneSearch* keep);

static bool arriving(float x, float y) {
	if (!arrivalFrames && !destination.ticks) return false;
	const float dx = x - destination.x / 16.f, dy = y - destination.y / 16.f;
	return dx*dx + dy*dy <= 48.f*48.f;
}

// Keeps every sector within the view distance (+ margin) of (x, y) loaded.
// `maxLoads` bounds the file reads per call.
static void updateSectors(float x, float y, int maxLoads) {
	updateIpls();
	const int size = s_hdr.sectorSize;
	const int cx = (int)floorf((x - s_hdr.originX) / size), cy = (int)floorf((y - s_hdr.originY) / size);
	const int reach = dbg::opts.fogView + SECTOR_MARGIN;
	const int r = (reach + size - 1) / size;
	// the window is decided for the centre of the current sector, so it only
	// changes when the player crosses a sector edge (no per-frame work)
	const int px = s_hdr.originX + cx * size + size / 2, py = s_hdr.originY + cy * size + size / 2;
	auto inWindow = [&](int sx, int sy) {
		const int x0 = s_hdr.originX + sx * size, y0 = s_hdr.originY + sy * size;
		const int dx = px < x0 ? x0 - px : px > x0 + size ? px - x0 - size : 0;
		const int dy = py < y0 ? y0 - py : py > y0 + size ? py - y0 - size : 0;
		return dx * dx + dy * dy <= reach * reach;
	};
	if (cx != s_centerX || cy != s_centerY || r != s_windowR) {
		if (s_centerX != -9999 && (iabs(cx - s_centerX) > r || iabs(cy - s_centerY) > r))
			clearView(arriving(x,y) ? &destination : nullptr);
		for (Sector& sc : s_sectors)
			if (sc.used && !inWindow(sc.sx, sc.sy)) freeSector(sc);
		s_centerX = cx;
		s_centerY = cy;
		s_windowR = r;
		s_windowDirty = s_nearDirty = true;
	}
	if (!s_windowDirty) return;
	// Each ring visits a coordinate once. New loads never need a second
	// lookup in this pass. Rebuild after any eviction on the next pass.
	uint32_t rows[32] = {};
	const int origin[] = {cx - r, cy - r};
	// Low half counts sectors, high half counts instances. Only successful
	// loads change these totals during this pass.
	uint32_t totals = worldSectorRows(s_sectors, WORLD_SECTOR_SLOTS, origin, rows);
	bool missing = false, nearMissing = false;
	auto visit = [&](int sx, int sy, int ring) {
		if (sx < 0 || sx >= s_hdr.gridW || sy < 0 || sy >= s_hdr.gridH || !inWindow(sx, sy)) return true;
		if (maxLoads > 0 && loadSector(sx, sy, totals)) {
			--maxLoads;
			return true;
		}
		missing = true;
		if (ring <= 1) nearMissing = true;
		// Later rings cannot reveal a closer gap. Failed reads leave
		// budget for a different sector, so continue in that case.
		return maxLoads > 0;
	};
	if (r < 16) {
		for (int ring = 0; ring <= r; ++ring) {
			unsigned row = r - ring;
			for (;;) {
				const uint64_t next = worldSectorNextRow(rows, r, ring, row);
				uint32_t columns = uint32_t(next);
				if (!columns) break;
				row = next >> 32;
				while (columns) {
					if (!visit(origin[0] + __builtin_ctz(columns), origin[1] + int(row), ring)) goto done;
					columns &= columns - 1;
				}
				++row;
			}
		}
	} else {
		// Oversized windows cannot be represented by the 32-bit row masks.
		for (int ring = 0; ring <= r; ++ring)
			for (int sy = cy - ring; sy <= cy + ring; ++sy)
				for (int sx = cx - ring; sx <= cx + ring; ++sx) {
					if (iabs(sx - cx) != ring && iabs(sy - cy) != ring) continue;
					bool have = false;
					for (const Sector& sc : s_sectors)
						if (sc.used && sc.sx == sx && sc.sy == sy) { have = true; break; }
					if (!have && !visit(sx, sy, ring)) goto done;
				}
	}
done:
	s_windowDirty = missing;
	s_nearDirty = nearMissing;
	s_stats.sectors = uint16_t(totals);
	s_stats.instances = uint16_t(totals >> 16);
}

// ----------------------------------------------------------------------------
// Scan: distance / time / frustum tests over the sector window (CRenderer::
// ScanWorld + SetupEntityVisibility, reduced). Fills the visible list and the
// nearest not-yet-loaded models.
// ----------------------------------------------------------------------------
struct Cam {
	int32_t eye[3];               // 1/16 m
	int16_t f[4], r[4], u[4];     // SA camera basis, 4.12
	bool frustum;
	int32_t view;                 // 1/16 m
	int16_t tanX = 3153, tanY = 2365, secX = 5170, secY = 4730;
	int hour;
};

// scan() consumes last frame's table before draw() clears it. The result
// lives in Vis::Retained throughout submission, including both LOD passes.
static constexpr int DRAWN_HASH = 512;
static_assert(DRAWN_HASH > WORLD_VISIBLE_MAX);
static const Inst* s_drawn[DRAWN_HASH];
static constexpr int32_t NEW_MARGIN = 192;   // polys a newcomer needs on top of its estimate

// Keep exact position keys across sector reloads. A model ID alone cannot
// distinguish two placements of the same building.
struct HdDrawn { int32_t pos[3]; uint16_t model, gen; };
static constexpr int HD_DRAWN = 512;
static HdDrawn s_hdDrawn[HD_DRAWN];
static uint16_t s_hdGen = 1;

static_assert(DRAWN_HASH == 512 && HD_DRAWN == 512 && sizeof(HdDrawn) == 16 &&
              offsetof(HdDrawn, model) == 12 && offsetof(HdDrawn, gen) == 14);
static_assert(offsetof(Inst, pos) == 0 && offsetof(Inst, m) == 12 &&
              offsetof(Inst, lodSwitch) == 32 && offsetof(Inst, linkedModel) == 34);
static_assert(offsetof(Cam, eye) == 0 && offsetof(Cam, frustum) == 36 && offsetof(Cam, view) == 40 && offsetof(Cam, hour) == 52);
static_assert(offsetof(ModelLite, drawDist) == 0 && offsetof(ModelLite, radius) == 2 &&
              offsetof(ModelLite, on) == 4 && offsetof(ModelLite, off) == 5);
static_assert(offsetof(Sector, c) == 12 && offsetof(Sector, reach) == 24);
extern "C" {
const Sector* worldNextVisibleSector(const Cam*, const Sector*, const Sector*, unsigned);
bool worldWasDrawn(const Inst* const*, const Inst*);
void worldMarkDrawn(const Inst**, const Inst*);
bool worldHdDrawn(const HdDrawn*, const int32_t*, unsigned, unsigned);
void worldMarkHd(HdDrawn*, const int32_t*, unsigned, unsigned);
void worldSphereCenter(const Cam*, const Inst*, const int32_t*, int32_t*);
int worldWideFrustum(const Cam*, int, int, int, int);
void worldSubmitMatrix(volatile s32*, const Inst*, int, const int32_t*);
}

static bool wasDrawn(const Inst* p) { return worldWasDrawn(s_drawn, p); }
static void markDrawn(const Inst* p) { worldMarkDrawn(s_drawn, p); }
static void markHdDrawn(const Inst& in) { worldMarkHd(s_hdDrawn, in.pos, in.model, s_hdGen); }
static bool hdDrawnFor(const Inst& lod) { return worldHdDrawn(s_hdDrawn, lod.pos, lod.linkedModel, s_hdGen); }

#ifdef ARM9
static_assert(MAX_WANTS == 8 && sizeof(Want) == 8 && offsetof(Want, key) == 4);
extern "C" int streamWant(void*, int, unsigned, int32_t);
#endif
static void addWant(uint16_t model, int32_t key) {
#ifdef ARM9
	s_numWant = streamWant(s_want, s_numWant, model, key);
#else
	for (int i = 0; i < s_numWant; i++)
		if (s_want[i].model == model) {
			if (key >= s_want[i].key) return;
			while (i > 0 && s_want[i - 1].key > key) {
				s_want[i] = s_want[i - 1];
				i--;
			}
			s_want[i] = { model, key };
			return;
		}
	int pos = s_numWant;
	if (pos == MAX_WANTS) {
		if (key >= s_want[MAX_WANTS - 1].key) return;
		pos = MAX_WANTS - 1;
	} else {
		s_numWant++;
	}
	while (pos > 0 && s_want[pos - 1].key > key) {
		s_want[pos] = s_want[pos - 1];
		pos--;
	}
	s_want[pos] = { model, key };
#endif
}

// Sector and instance range checks bound each delta to +/-0x6000.
// The tighter model sphere can shift beyond that range, so use full
// products there. Keep one Q12 shift after the complete dot product.
static_assert(offsetof(Cam, f) == 12 && offsetof(Cam, r) == 20 && offsetof(Cam, u) == 28 &&
              offsetof(Cam, tanX) == 44 && offsetof(Cam, tanY) == 46 &&
              offsetof(Cam, secX) == 48 && offsetof(Cam, secY) == 50);
static inline int32_t project(const int16_t* axis, int32_t dx, int32_t dy, int32_t dz) {
	return (dx * axis[0] + dy * axis[1] + dz * axis[2]) >> 12;
}

// Sphere vs the view frustum, camera-relative 1/16 m. tan(hfov) 0.7698 /
// 0.5774 and sec 1.262 / 1.155 for the 60 deg 4:3 projection (4.12).
template<bool packed>
static inline bool inFrustum(const Cam& c, int32_t dx, int32_t dy, int32_t dz, int32_t rad) {
	if constexpr (packed) return worldInFrustum(&c, dx, dy, dz, rad);
	const int32_t z = project(c.f, dx, dy, dz);
	if (z <= -rad) return false;
	const int32_t x = project(c.r, dx, dy, dz);
	if (iabs(x) > ((z * c.tanX) >> 12) + ((rad * c.secX) >> 12)) return false;
	const int32_t y = project(c.u, dx, dy, dz);
	return iabs(y) <= ((z * c.tanY) >> 12) + ((rad * c.secY) >> 12);
}

#if defined(SANOPENDREAS_ASMTEST)
void frustumTest(FILE* out) {
	Cam c{};
	c.f[1] = c.r[0] = c.u[2] = 4096;
	unsigned errors = 0, cases = 0;
	auto check = [&](int x, int y, int z, int radius) {
		errors += inFrustum<true>(c, x, y, z, radius) != inFrustum<false>(c, x, y, z, radius);
		++cases;
	};
	for (int radius : {0, 1, 256, 4096}) {
		for (int d = -1; d <= 1; ++d) {
			check(0, -radius + d, 0, radius);
			for (int sign : {-1, 1}) {
				check(sign * (3153 + ((radius * 5170) >> 12) + d), 4096, 0, radius);
				check(0, 4096, sign * (2365 + ((radius * 4730) >> 12) + d), radius);
			}
		}
	}
	uint32_t seed = 23;
	auto random = [&]() { seed = seed * 1664525u + 1013904223u; return int(seed >> 16); };
	for (int n = 0; n < 4096; ++n) {
		for (auto axis : {c.f, c.r, c.u})
			for (int k = 0; k < 3; ++k) axis[k] = random() % 8193 - 4096;
		const int x = random() % 49153 - 24576, y = random() % 49153 - 24576;
		const int z = random() % 49153 - 24576;
		check(x, y, z, random() & 4095);
	}
	fprintf(out, "frustum errors=%u/%u\n", errors, cases);
}
#endif

struct HiddenCounts { uint16_t wires, clutter, poles; };
struct ScanFilter {
	const ModelLite* models;
	unsigned count, hidden, missingOnly;
	HiddenCounts* counters;
	uint32_t gates;
};
struct Motion {
	int x, y, dx, dy, length2;
};
static_assert(sizeof(ScanFilter) == 24 && sizeof(HiddenCounts) == 6 && sizeof(Motion) == 20);
static_assert(offsetof(Inst, model) == 30 && EVICTED == 510 && DETAIL_WIRES == 1 &&
              DETAIL_CLUTTER == 2 && DETAIL_POLES == 4);
extern "C" {
uint64_t worldNextCandidate(const Cam*, const Inst*, const Inst*, const ScanFilter*);
int worldFutureD2(const Motion*, const Inst*, int);
int worldRetain(const Motion*, const Inst*, int, int);
int worldPredictionCost(const Motion*, const Inst*, const Want*, int);
uint64_t worldNextLoading(const Slot*, unsigned, unsigned);
int64_t worldCenterD2(const int32_t*);
void worldDoorMatrix(volatile s32*, const Inst*, int, const int32_t*, int, int);
}

// Only immutable sector geometry goes here. Model readiness, tighter
// spheres, linked LODs, requests and LRU updates are replayed every scan.
struct Candidate {
	const Inst* in;
	uint32_t distanceAndFlag; // accepted squared distances are below 0x6000^2
};
constexpr uint32_t OUTSIDE = 1u << 31;
static Candidate s_cache[WORLD_VISIBLE_MAX];
static int s_cached;
static Cam s_cacheCam;
static uint8_t s_cacheFilter;
static HiddenCounts s_cacheHidden;

#ifdef ARM9
extern "C" bool worldCameraEqual(const Cam*, const Cam*);
extern "C" void worldCameraBasis(Cam*, int, int, int, int);
#endif

static bool sameView(const Cam& c, uint8_t hidden) {
	if (!s_viewValid || !c.frustum || hidden != s_cacheFilter) return false;
#ifdef ARM9
	return worldCameraEqual(&c, &s_cacheCam);
#else
	if (c.view != s_cacheCam.view || c.tanX != s_cacheCam.tanX ||
	    c.tanY != s_cacheCam.tanY || c.hour != s_cacheCam.hour) return false;
	for (int k = 0; k < 3; ++k)
		if (c.eye[k] != s_cacheCam.eye[k] || c.f[k] != s_cacheCam.f[k] ||
		    c.r[k] != s_cacheCam.r[k] || c.u[k] != s_cacheCam.u[k]) return false;
	return true;
#endif
}

// Linked model readiness can change during streaming even with a fixed camera.
static __attribute__((noinline)) bool skipDistantHd(const Inst& in) {
	const uint16_t linked = s_models[in.linkedModel].slotIndex();
	if (linked != NONE && s_slots[linked].state == SLOT_READY) return true;
	if (legacyLod) return linked == NONE;
	// Keep resident HD until its fallback arrives. Only start a distant
	// HD load when the linked LOD failed.
	const uint16_t hd = s_models[in.model].slotIndex();
	if (hd != NONE && s_slots[hd].state == SLOT_READY) return false;
	return linked == NONE || s_slots[linked].state != SLOT_FAILED;
}

static inline bool skipLinked(const Inst& in, int32_t d2, int32_t sw) {
	return sw && !(in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels &&
	       d2 >= sw * sw && skipDistantHd(in);
}

template<bool direct = false, int stride = 1, class Visit>
static inline __attribute__((always_inline)) HiddenCounts scanGeometry(const Cam& c, uint8_t hidden, Visit visit, int first = 0) {
	HiddenCounts counts{};
	const uint32_t gates = s_movingGates ? s_scriptModels[24] | (uint32_t(s_scriptModels[25]) << 16) : UINT32_MAX;
	const ScanFilter filter{s_models, s_hdr.numModels, hidden, stride > 1, &counts, gates};
	for (int sector = first; sector < WORLD_SECTOR_SLOTS; sector += stride) {
		const Sector* next = worldNextVisibleSector(&c, s_sectors + sector, s_sectors + WORLD_SECTOR_SLOTS,
		                                            stride * sizeof(Sector));
		if (!next) break;
		sector = int(next - s_sectors);
		const Sector& sc = *next;
		if (!sc.count) continue;
		const Inst* end = sc.inst + sc.count;
		for (const Inst* cursor = sc.inst; cursor < end;) {
			const uint64_t hit = worldNextCandidate(&c, cursor, end, &filter);
			const auto* candidate = reinterpret_cast<const Inst*>(uintptr_t(hit));
			if (!candidate) break;
			cursor = candidate + 1;
			const Inst& in = *candidate;
			if (const auto* g=shutter(in); g && g->lift==scm::Garage::Travel) continue;
			const uint32_t result = hit >> 32;
			const int32_t d2 = result & ~OUTSIDE;
			if constexpr (direct) {
				if (skipLinked(in, d2, (in.lodSwitch & 0x7FFF) * 16)) continue;
			}
			visit(in, d2, !(result & OUTSIDE));
		}
	}
	return counts;
}

#ifdef SANOPENDREAS_ASMTEST
uint32_t cacheHits, cacheMisses, cacheChecks, cacheErrors;

static void checkCache(const Cam& c, uint8_t hidden) {
	int n = 0;
	const auto counts = scanGeometry(c, hidden, [&](const Inst& in, int32_t d2, bool inside) {
		if (n >= s_cached || s_cache[n].in != &in ||
		    s_cache[n].distanceAndFlag != (uint32_t(d2) | (inside ? 0 : OUTSIDE))) ++cacheErrors;
		++n;
	});
	if (n != s_cached || counts.wires != s_cacheHidden.wires ||
	    counts.clutter != s_cacheHidden.clutter || counts.poles != s_cacheHidden.poles) ++cacheErrors;
	++cacheChecks;
}
#endif

// Only missing LOD models need this calculation. Keep it out of ITCM.
static __attribute__((noinline)) int32_t lodPriority(const Inst& in, int32_t d2, int32_t sw, int32_t want) {
	const uint16_t hd = s_models[in.linkedModel].slotIndex();
	const bool ready = hd != NONE && s_slots[hd].state == SLOT_READY;
	if (legacyLod) {
		if (d2 < sw * sw && !ready && (hd == NONE || s_slots[hd].state != SLOT_FAILED)) {
			const ModelLite& detail = s_models[in.linkedModel];
			const int32_t reach = std::min<int32_t>(0x6000, std::max<int32_t>(detail.drawDist * 16, sw) + detail.radius * 16);
			if (d2 < reach * reach) want += 48 * 16;
		}
	} else if (ready && d2 < sw * sw && hdDrawnFor(in)) {
		// A drawn HD counterpart covers this instance. Keep the LOD
		// eligible but spend this frame's budget on holes first.
		want += 48 * 16;
	} else if (!ready && d2 < (48 * 16) * (48 * 16) &&
	           (hd == NONE || s_slots[hd].state != SLOT_FAILED)) {
		want += 48 * 16;
	} else if (want > 32 * 16) {
		want = std::max<int32_t>(32 * 16, want - 32 * 16);
	}
	return want;
}

template<class Visit>
static __attribute__((noinline)) void scanProps(const Cam& c, Visit visit) {
	// Script transforms may change independently of the sector scan cache.
	for (const auto& p : s_props) {
		if (!p.visible) continue;
		const auto& in = p.in;
		const int dx = (in.pos[0] >> 8) - c.eye[0], dy = (in.pos[1] >> 8) - c.eye[1],
		          dz = (in.pos[2] >> 8) - c.eye[2];
		const int rad = p.renderRadius, reach = c.view + rad;
		if (reach > 0x6000 || iabs(dx) > reach || iabs(dy) > reach || iabs(dz) > reach) continue;
		const int d2 = dx*dx + dy*dy + dz*dz;
		if (d2 <= reach*reach) visit(in, d2, !c.frustum || inFrustum<true>(c, dx, dy, dz, rad), &p);
	}
}

// The moving path stays in ITCM. Only build a list once a view repeats.
template<bool cached>
static inline __attribute__((always_inline)) void scanPass(const Cam& c, uint8_t hidden) {
	s_numVis = 0;
	s_numGround = 0;
	s_numWant = 0;
#ifdef SANOPENDREAS_ASMTEST
	s_stats.missing = s_stats.missingNear = 0;
#endif
#ifdef SANOPENDREAS_PREDICTTEST
	probeCount = 0;
#endif
	const Motion motion{c.eye[0], c.eye[1], leadDx, leadDy, leadDx * leadDx + leadDy * leadDy};
	uint16_t candidates = 0, culled = 0;
	auto visit = [&](const Inst& in, int32_t d2, bool inView, const Prop* prop=nullptr) __attribute__((always_inline)) {
		const int32_t rad = s_models[in.model].radius * 16;
		const int32_t sw = (in.lodSwitch & 0x7FFF) * 16;
		if constexpr (cached) {
			if (skipLinked(in, d2, sw)) return;
		}
		candidates++;
		const uint16_t si = s_models[in.model].slotIndex();
		// Match LODs through the HD name, including abbreviated LOD names.
		const uint16_t base = (in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels ?
		                      in.linkedModel : in.model;
#ifdef SANOPENDREAS_PREDICTTEST
		if (inView && c.frustum && (in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels) {
			if (probeCount < WORLD_VISIBLE_MAX) lodProbe[probeCount++] = &in;
			else ++lodOverflow;
		}
#endif
		int32_t visRad = rad;
		int64_t visD2 = d2;
		if (inView && c.frustum && si != NONE && s_slots[si].state == SLOT_READY &&
		    rad > s_slots[si].bounds.radius + 8 * 16) {
			const Slot& s = s_slots[si];
			int32_t center[3];
			worldSphereCenter(&c, &in, s.bounds.center, center);
			visRad = s.bounds.radius;
			inView = worldWideFrustum(&c, center[0], center[1], center[2], visRad);
			if (inView) visD2 = worldCenterD2(center);
		}
		if (!inView) {
			if (si == NONE) return;
			// Keep the normal turn-around margin except behind a moving car.
			if (worldRetain(&motion, &in, d2, rad)) s_slots[si].lastUse = s_frame;
			culled++;
			return;
		}
		const int32_t d = visD2 > INT_MAX ? c.view + visRad : (int32_t)sqrt32((uint32_t)visD2);
		const int32_t near = d - visRad > 0 ? d - visRad : 0;
#ifdef SANOPENDREAS_ASMTEST
		if (si == NONE || s_slots[si].state != SLOT_READY) {
			++s_stats.missing;
			if (near < 64 * 16) ++s_stats.missingNear;
		}
#endif
		if (c.frustum && near < 24 * 16 && !(in.lodSwitch & 0x8000) &&
		    (s_models[in.model].detail & SURFACE) && (si == NONE || s_slots[si].state != SLOT_READY) &&
		    s_numGround < MAX_GROUND_PATCHES)
			s_ground[s_numGround++] = &in;
		if (si == NONE) {
			int32_t want = near;
			// Advance approaching models without jumping the foreground queue.
			if ((leadDx | leadDy) && near > 32 * 16) {
				const int future = worldFutureD2(&motion, &in, d2);
				if (future < d2) want = std::max<int32_t>(32 * 16, (int)sqrt32(future) - rad);
			}
			if ((in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels)
				want = lodPriority(in, d2, sw, want);
			if ((s_models[base].detail & SURFACE) && want < 80 * 16) want -= 48 * 16;
			if (s_models[in.model].detail & FRONT) want = -4096;
			if (s_models[in.model].detail & TERMINAL) want = -2048;
			addWant(in.model, want);
			return;
		}
		Slot& s = s_slots[si];
		if (s.state == SLOT_FAILED && s.failure.retry) {
			// Revisit nearby road failures before the car passes them. The
			// GX list may fit across multiple blocks once memory is released.
			const bool road = (leadDx || leadDy) && near < 64 * 16 && (s_models[base].detail & SURFACE);
			if (s_frame - s.lastUse < (road ? 16u : 120u)) return;
			const auto heap = mem::stats(mem::REGION_STREAM);
			if (s.failure.bytes <= heap.largestFree || (road && s.failure.bytes <= heap.capacity - heap.used && heap.largestFree >= 1024)) {
				freeSlot(s);
				addWant(in.model, near);
				return;
			}
			s.lastUse = s_frame;
		}
		if (near < 64 * 16 && s.state != SLOT_FAILED) s.lastUse = s_frame;
		if ((s.state == SLOT_READING || s.state == SLOT_LOADING) && near < s.priority) s.priority = near;
		if (s.state == SLOT_READY) s.priority = near;
		if (s.state != SLOT_READY || !c.frustum) return;
		// Surface distance keeps wide ground and nearby houses ahead of
		// huge models behind them. The distance bands keep the foreground
		// ahead even when a distant object was drawn in the last frame.
		const uint8_t was = wasDrawn(&in);
		if (was) s.lastUse = s_frame;
		// Roads and supporting terrain must precede small foreground props.
		// Use the HD sphere for both halves so the fallback stays in its pass.
		const int reach = (s_models[base].radius + 32) * 16;
		// Shop pavements can be part of a block with no road flag.
		const bool exitFloor = in.model == s_exitFloor && near == 0;
		const bool ground = exitFloor || (s_models[base].detail & (TERMINAL | FRONT)) || ((s_models[base].detail & SURFACE) && d2 < reach * reach);
		const int32_t apparent = visRad >= near + 64 ? 1023 : div32(visRad << 10, near + 64);
		const unsigned rankFlags = (was ? 1 : 0) | (ground ? 2 : 0) | (exitFloor ? 4 : 0) |
		                           (in.lodSwitch & 0x8000 ? 0 : 8) | (prop && prop->drawLast ? 16 : 0);
		// Admission ignores the sort band and flags.
		static_assert(4*32768 + 4096 + 1024 + 256 + 8000*3 + 1023 < (1<<18));
		const uint32_t rank = worldVisibilityRank(near, c.view, apparent, rankFlags);
		const uint8_t flags = (was ? Vis::Retained : 0) | (near == 0 ? Vis::Inside : 0) |
		                      (prop && prop->scorched ? Vis::Scorched : 0);
		s_numVis = worldAdmitVisible(s_vis, s_numVis, &in, rank | (uint32_t(flags) << 29));
	};

	HiddenCounts counts;
	if constexpr (cached) {
		counts = s_cacheHidden;
		for (int i = 0; i < s_cached; ++i) {
			const auto& entry = s_cache[i];
			visit(*entry.in, entry.distanceAndFlag & ~OUTSIDE, !(entry.distanceAndFlag & OUTSIDE));
		}
	} else {
		counts = scanGeometry<true>(c, hidden, visit);
	}
	scanProps(c, visit);
	s_stats.candidates = candidates;
	s_stats.culledFrustum = culled;
	s_stats.hiddenWires = counts.wires;
	s_stats.hiddenClutter = counts.clutter;
	s_stats.hiddenPoles = counts.poles;
}

static ITCM_CODE __attribute__((noinline)) void scanMoving(const Cam& c, uint8_t hidden) {
	scanPass<false>(c, hidden);
}

// -1 means a new view. An oversized list stays disabled until the view changes.
static void buildCache(const Cam& c, uint8_t hidden) {
	s_cached = 0;
	s_cacheHidden = scanGeometry(c, hidden, [](const Inst& in, int32_t d2, bool inside) {
		if (s_cached < WORLD_VISIBLE_MAX)
			s_cache[s_cached] = { &in, uint32_t(d2) | (inside ? 0 : OUTSIDE) };
		++s_cached;
	});
}

static inline void rememberView(const Cam& c, uint8_t hidden) {
	s_viewValid = c.frustum;
	s_cacheCam = c;
	s_cacheFilter = hidden;
	s_cached = -1;
}

static void scan(const Cam& c) {
	const uint8_t hidden = detailFilter();
	const bool repeat = sameView(c, hidden);
#ifdef SANOPENDREAS_ASMTEST
	const bool hit = repeat && s_cached >= 0 && s_cached <= WORLD_VISIBLE_MAX;
#endif
	if (!repeat) {
		rememberView(c, hidden);
	} else if (s_cached < 0) {
		buildCache(c, hidden);
	}
#ifdef SANOPENDREAS_ASMTEST
	if (hit) {
		++cacheHits;
#ifdef SANOPENDREAS_CACHECHECK
		checkCache(c, hidden);
#endif
	} else ++cacheMisses;
#endif
	if (s_cached >= 0 && s_cached <= WORLD_VISIBLE_MAX) scanPass<true>(c, hidden);
	else scanMoving(c, hidden);
}

#ifdef SANOPENDREAS_ASMTEST
// After the last timing window, exercise key changes without moving the player.
void cacheTest(FILE* out) {
	// Sector streaming may invalidate the last scan during a drive.
	// Verify the incoming state, then exercise a known cacheable key.
	Cam base = s_cacheCam;
	const uint8_t filter = s_cacheFilter;
	const bool valid = s_viewValid;
	const bool incomingError = sameView(base, filter) != (valid && base.frustum);
	base.frustum = true;
	rememberView(base, filter);
	unsigned errors = !sameView(base, filter);
	for (int k = 0; k < 3; ++k) {
		Cam c = base;
		++c.eye[k]; errors += sameView(c, filter);
		c = base; ++c.f[k]; errors += sameView(c, filter);
		c = base; ++c.r[k]; errors += sameView(c, filter);
		c = base; ++c.u[k]; errors += sameView(c, filter);
	}
	Cam c = base;
	++c.view; errors += sameView(c, filter);
	c = base; ++c.hour; errors += sameView(c, filter);
	c = base; c.frustum = false; errors += sameView(c, filter);
	errors += sameView(base, filter ^ 1);
	buildCache(base, filter);
	if (s_cached <= WORLD_VISIBLE_MAX) checkCache(base, filter);
	invalidateGeometry();
	errors += sameView(base, filter);
	fprintf(out, "view errors=%u/19 candidates=%d checks=%lu mismatches=%lu initialValid=%d\n",
	        errors + incomingError, s_cached, cacheChecks, cacheErrors, (int)valid);
}
#endif

static Cam makeCam(float ex, float ey, float ez, float yaw, float pitch, bool frustum) {
	Cam c{};
	c.eye[0] = (int32_t)(ex * 16.0f);
	c.eye[1] = (int32_t)(ey * 16.0f);
	c.eye[2] = (int32_t)(ez * 16.0f);
	// sky::draw basis converted to SA axes: GL (x, y, z) -> SA (x, -z, y)
	// libnds angles: 32768 = full circle
	const s16 ay = (s16)((int)(yaw * 5215.19f) & 0x7FFF), ap = (s16)((int)(pitch * 5215.19f) & 0x7FFF);
	const s32 sy = sinLerp(ay), cy = cosLerp(ay), sp = sinLerp(ap), cp = cosLerp(ap);
#ifdef ARM9
	worldCameraBasis(&c, sy, cy, sp, cp);
#else
	c.f[0] = (int16_t)(-(cp * sy) >> 12); c.f[1] = (int16_t)((cp * cy) >> 12); c.f[2] = (int16_t)-sp;
	c.r[0] = (int16_t)cy;                 c.r[1] = (int16_t)sy;                c.r[2] = 0;
	c.u[0] = (int16_t)(-(sp * sy) >> 12); c.u[1] = (int16_t)((sp * cy) >> 12); c.u[2] = (int16_t)cp;
#endif
	c.frustum = frustum;
	c.view = (dbg::opts.fogView + 10) * 16;
	c.hour = (int)(player::minutesToday() / 60.0f);
	return c;
}

// Search one quarter of the resident window at a time. Reuse the
// renderer's hour, detail, frustum, distance and linked LOD checks.
static void predictModel(int dx, int dy, u32 start, u32 budget) {
	static unsigned slice;
	if (!s_viewValid || !dbg::opts.world || s_area || s_boost || s_nearDirty || job.owner || scratchSource) return;
	if (ahead.data) {
		if (ahead.bytes == ahead.source.size) return;
		const u32 bytes = std::min<u32>(4096, ahead.source.size - ahead.bytes);
		const auto& src = ahead.source;
		const bool ok = src.baked ? readGx(src.offset + ahead.bytes, ahead.data + ahead.bytes, bytes)
		                          : src.pack().read(src.offset + ahead.bytes, ahead.data + ahead.bytes, bytes);
		if (!ok) {
			dropPrediction();
			return;
		}
		ahead.bytes += bytes;
		return;
	}
	Cam future = s_cacheCam;
	future.eye[0] += dx + dx / 2;
	future.eye[1] += dy + dy / 2;
	int best = INT_MAX;
	uint16_t model = NONE;
	const Motion motion{future.eye[0], future.eye[1], dx, dy, dx * dx + dy * dy};
	scanGeometry<true, 4>(future, s_lastDetailFilter, [&](const Inst& in, int32_t d2, bool inside) {
		if (!inside) return;
		const int penalty = worldPredictionCost(&motion, &in, s_want, s_numWant);
		if (penalty < 0) return;
		const int near = (int)sqrt32(d2) - s_models[in.model].radius * 16 + penalty;
		if (near < best) { model = in.model; best = near; }
	}, slice++ & 3);
	if (model == NONE || timing::usSince(start) + 500 >= budget) return;
	ModelSource src{};
	if (!findSource(model, src) || !src.size || src.size > 24 * 1024) return;
	auto* data = (uint8_t*)mem::reserveScratchTail(src.size);
	if (!data) return;
	ahead = {src, data, s_frame, 0, dx, dy, model};
#ifdef SANOPENDREAS_ASMTEST
	++s_stats.predicted;
#endif
}

// ----------------------------------------------------------------------------
// Streaming step: finish loads whose textures arrived, then start the nearest
// wanted models, until the time budget is spent.
// ----------------------------------------------------------------------------
static void stream(u32 budgetUs, int maxStarts, int dx = 0, int dy = 0) {
	if (ahead.data && (dx * ahead.dx + dy * ahead.dy <= 0 || s_frame - ahead.frame > 36))
		dropPrediction();
	const u32 t0 = timing::ticks();
	// Finish an interrupted copy before file I/O can consume the frame.
	// This releases the builder and lets another model compile below.
	bool worked = job.words && finishLoad(*job.owner, t0, budgetUs);
	for (int n = 0; n < 2 && timing::usSince(t0) < budgetUs; n++) {
		const int parse = worldParseSlot(s_slots, WORLD_MODEL_SLOTS);
		if (parse < 0) break;
#ifdef SANOPENDREAS_DEBUG
		const u32 parseT0 = timing::ticks();
#endif
		finishRead(s_slots[parse]);
#ifdef SANOPENDREAS_DEBUG
		s_stats.modelParseUs += timing::usSince(parseT0);
#endif
		worked = true;
	}
	for (int reads = 0; reads < 2 && timing::usSince(t0) < budgetUs; reads++) {
		const int best = worldReadSlot(s_slots, WORLD_MODEL_SLOTS);
		if (best < 0) break;
		Slot& s = s_slots[best];
		const u32 left = s.read.size - s.read.done;
		const u32 bytes = left < MODEL_READ_BYTES ? left : MODEL_READ_BYTES;
		Pack& pack = s.read.interior ? streaming::g_interiors : streaming::g_models;
#ifdef SANOPENDREAS_DEBUG
		const u32 readT0 = timing::ticks();
#endif
		const u32 offset = s.read.offset + s.read.done;
		auto* dst = (uint8_t*)s.blob + s.read.done;
		const bool readOk = s.baked ? readGx(offset, dst, bytes) : pack.read(offset, dst, bytes);
#ifdef SANOPENDREAS_DEBUG
		s_stats.modelReadUs += timing::usSince(readT0);
		if (!s.baked) {
			s_stats.modelSeekUs += pack.lastSeekUs();
			s_stats.modelDataUs += pack.lastDataUs();
		}
#endif
		if (!readOk) {
			if (s.baked) { rejectGx(s); continue; }
			releaseSource(s);
			s.failure = {s.read.done, s.read.size != 0};
			s.state = SLOT_FAILED;
			continue;
		}
		s.read.done += bytes;
		worked = true;
		if (s.read.done == s.read.size && timing::usSince(t0) < budgetUs) {
#ifdef SANOPENDREAS_DEBUG
			const u32 parseT0 = timing::ticks();
#endif
			finishRead(s);
#ifdef SANOPENDREAS_DEBUG
			s_stats.modelParseUs += timing::usSince(parseT0);
#endif
		}
	}
	for (int reads = 0; reads < 2 && timing::usSince(t0) < budgetUs; reads++) {
		if (s_stageBytes >= STAGE_BYTES) break;
		const int best = worldQueuedTexture(s_slots, WORLD_MODEL_SLOTS, s_tex);
		if (best < 0) break;
		TexEntry& t = s_tex[best];
		if (s_stageBytes && t.size > STAGE_BYTES - s_stageBytes) break;
#ifdef SANOPENDREAS_DEBUG
		const u32 readT0 = timing::ticks();
#endif
		void* buf = streamAlloc(t.size, mem::TAG_TEXTURE);
		if (!buf) break;
		Pack& pack = s_txds[t.txd].pad ? streaming::g_interiors : streaming::g_models;
		const bool readOk = pack.read(t.offset, buf, t.size);
#ifdef SANOPENDREAS_DEBUG
		s_stats.texReadUs += timing::usSince(readT0);
		s_stats.texSeekUs += pack.lastSeekUs();
		s_stats.texDataUs += pack.lastDataUs();
#endif
		if (readOk &&
		    t.size >= sizeof(ds::TexHeader) && ((const ds::TexHeader*)buf)->magic == DS_FOURCC('D', 'T', 'E', 'X')) {
			t.staging = buf;
			t.state = TEX_STAGED;
			s_staged[best >> 5] |= uploadBit(best);
			s_stageBytes += t.size;
			t.lastUse = s_frame;
		} else {
			mem::free(buf);
			t.state = TEX_FAILED;
		}
		worked = true;
	}
	int pendingLoads = 0;
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
		const uint64_t next = worldNextLoading(s_slots, i, WORLD_MODEL_SLOTS);
		pendingLoads += next >> 32;
		i = int(next);
		if (i == WORLD_MODEL_SLOTS) break;
		if (timing::usSince(t0) < budgetUs) worked |= finishLoad(s_slots[i], t0, budgetUs);
		pendingLoads += s_slots[i].state == SLOT_LOADING || s_slots[i].state == SLOT_READING;
	}
	// Script objects outside the camera still use the normal read/compile budget.
	for (auto pin : s_pins) if (pin && s_models[pin-1].slotIndex() == NONE)
		addWant(pin-1, -128*16);
	for (int i = 0; i < s_numWant && maxStarts > 0 && pendingLoads < (s_area == 14 ? 1 : MAX_LOADING) && timing::usSince(t0) < budgetUs; i++) {
		if (s_models[s_want[i].model].slotIndex() != NONE) continue;
#ifdef SANOPENDREAS_DEBUG
		const u32 startT0 = timing::ticks();
#endif
		const bool started = startLoad(s_want[i].model, s_want[i].key);
#ifdef SANOPENDREAS_DEBUG
		s_stats.startUs += timing::usSince(startT0);
#endif
		if (!started) continue;
		maxStarts--;
		pendingLoads++;
		worked = true;
	}
	// Only use spare time after serving the visible queue. Even when a
	// foreground allocation is deferred we can read into the scratch tail.
	// Repeated frames have no fresh view or request list. Only advance
	// existing reads then, without starting a speculative model.
	if ((dx || dy) && (s_lastDrawFrame + 1 == s_frame || ahead.data) &&
	    !s_groundFallback && !col::stats().missing && s_renderedUs <= 32000 &&
	    timing::usSince(t0) + 850 < budgetUs)
		predictModel(dx, dy, t0, budgetUs);
	s_numWant = 0;
	if (!worked && (s_frame & 15)) return;   // stats only when something changed
	const uint32_t models = worldSlotCounts(s_slots, WORLD_MODEL_SLOTS);
	const uint32_t counts = worldTextureCounts(s_tex, WORLD_TEX_ENTRIES);
	s_stats.modelsReady = (uint16_t)models;
	s_stats.modelsLoading = models >> 16;
	s_stats.textures = (uint16_t)counts;
	s_stats.texFailed = counts >> 16;
	s_stats.listBytes = s_listBytes;
	s_stats.texVram = s_texVram;
}

void resetRequests() {
	arrivalFrames = 0;
	destination = {};
	collisionRequest = {};
	entityCollision.search = {};
}

uint32_t loadingScene() { return destination.ticks ? nextTicket : 0; }

void cancelScene(uint32_t ticket) {
	if (ticket == loadingScene()) destination = {};
}

bool entityCollisionModel(uint16_t model) {
	return entityCollision.search.ticks && entityCollision.search.contains(model);
}

bool entityCollisionPending(float x, float y, float z, uint16_t& ticket) {
	return ready() && entityCollision.poll(s_hdr,x,y,z,ticket);
}

void requestCollision(float x, float y) {
	if (!ready()) return;
	SceneSearch request;
	if (!request.start(s_hdr,x,y,0,true)) return;
	if (collisionRequest.ticks && collisionRequest.x == request.x && collisionRequest.y == request.y) return;
	collisionRequest = request;
}

void loadScene(float x, float y, float z, float heading, bool directional) {
	arrivalFrames = 0;
	if (!ready() || !destination.start(s_hdr,x,y,z,false,heading,directional)) return;
	if (!++nextTicket) ++nextTicket;
}

static void serviceRequest(SceneSearch& q) {
	// CStreaming::LoadScene / CColStore::RequestCollision. Bound the wait even
	// if the destination cannot coexist with the current view in the DS heap.
	if (!q.ticks) return;
	if (!--q.ticks) {
		// Preserve partial progress across the warp even if the last slots
		// could not be allocated alongside the source scene.
		if (!q.collisionOnly && !q.scanning()) arrivalFrames = 30;
		return;
	}
	if (q.scanning()) {
		mem::Scratch scratch;
		auto* buf = (ds::WorldInstance*)scratch.alloc(sizeof(ds::WorldInstance)*q.Batch);
		if (!buf) return;
		if (!q.scan(s_file,s_hdr,buf,[&](ds::WorldInstance& in) {
			if (in.model >= s_hdr.numModels || (in.area != s_area && in.area != 13)) return;
			if (s_hdr.version == 6) in.ipl = 0;
			if (in.ipl && !(in.ipl & s_iplActive)) return;
			if (s_editCount) {
				Inst placement{};
				memcpy(placement.pos,in.pos,sizeof in.pos);
				placement.area = in.area;
				placement.ipl = in.ipl;
				for (unsigned i=0; i<s_editCount; ++i) {
					const auto& edit = s_edits[i];
					if (edit.original != in.model || !edit.matches(placement)) continue;
					if (edit.disabled || edit.current >= s_hdr.numModels) return;
					in.model = edit.current;
					break;
				}
			}
			const auto& m = s_models[in.model];
			if (m.detail & s_lastDetailFilter) return;
			if (&q == &entityCollision.search) {
				const int radius = col::nearbyRadius(in.model,in.pos,q.x,q.y,q.z);
				if (radius >= 0) q.consider(in,radius,true);
			} else if (!q.collisionOnly || col::hasRecord(in.model)) q.consider(in,m.radius);
		})) q.ticks = 0;
		return;
	}
	// A large record may not fit until the player leaves the source. Let
	// smaller records through and let the local gather retry on arrival.
	if (q.collisionCursor < q.count &&
	    (col::prefetchModel(q.candidates[q.collisionCursor].model, &q == &entityCollision.search) || ++q.retries >= 3)) {
		++q.collisionCursor;
		q.retries = 0;
	}
	bool done = q.collisionCursor == q.count;
	if (done && &q == &entityCollision.search) {
		// The local gather can reclaim a remote record during a scan.
		// Retry missing records within the existing 120-step deadline.
		done = entityCollision.verify([](uint16_t model) {
			return !col::hasRecord(model) || col::residentModel(model);
		});
	}
	if (!q.collisionOnly) {
		int requested = 0, readyCount = 0;
		bool pending = false;
		for (int i=0; i<q.count; ++i) {
			const auto model = q.candidates[i].model;
			const int state = pinnedState(model);
			if (state > 0) ++readyCount;
			if (state) continue; // ready or failed
			pending = true;
			if (s_models[model].slotIndex() == NONE && requested++ < 2) addWant(model,-96*16+i);
		}
		// The source view can occupy the last usable slots. After collision
		// prefetch, allow the warp to release them if nothing else becomes ready.
		if (readyCount > q.bestReady) {
			q.bestReady = readyCount;
			q.stalled = 0;
		}
		if (done && pending && ++q.stalled < 24) done = false;
	}
	if (done) {
		q.ticks = 0;
		if (!q.collisionOnly) arrivalFrames = 30;
	}
}

bool update(float x, float y, float leadX, float leadY, bool automatic) {
	if (!ready()) return false;
	if (s_fallenCount && !s_area && !(s_frame&15)) clearDistantProps(int(x),int(y));
	const bool arrival = arriving(x,y);
	if (arrivalFrames && !arrival) --arrivalFrames;
	if (!automatic) {
		s_numWant = 0;
		leadDx = leadDy = 0;
		if (!arrival && !destination.ticks && !collisionRequest.ticks && !entityCollision.search.ticks &&
		    std::none_of(std::begin(s_pins),std::end(s_pins),[](uint16_t pin){ return pin != 0; })) return false;
	}
	// draw() precedes update(). The previous tick's cost only reflects
	// a complete frame if a draw was submitted on that tick.
	if (s_previousDraw) s_renderedUs = timing::frameUs();
	s_previousDraw = s_lastDrawFrame == s_frame;
	const u32 t0 = timing::ticks();
	s_frame++;
	s_readEvictions = 0;
	const uint8_t hidden = detailFilter();
	if (hidden != s_lastDetailFilter) {
		s_lastDetailFilter = hidden;
		for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
			Slot& s = s_slots[i];
			if (s.state != SLOT_FREE && (s_models[s.model].detail & hidden)) freeSlot(s);
		}
	}
#ifdef SANOPENDREAS_DEBUG
#ifdef SANOPENDREAS_ASMTEST
	slowestCompileUs = compileCount = compileFailures = compileSlices = 0;
	slowestModel = NONE;
#endif
	s_stats.sectorUs = s_stats.modelReadUs = s_stats.modelSeekUs = s_stats.modelDataUs =
		s_stats.modelParseUs = s_stats.texReadUs = s_stats.texSeekUs = s_stats.texDataUs =
		s_stats.compileUs = s_stats.startUs = 0;
	const u32 sectorT0 = timing::ticks();
#endif
	if (automatic || arrival) updateSectors(x, y, s_boost ? 4 : 2);
	else updateIpls();
	if (arrivalFrames && arrival) --arrivalFrames;
	entityCollision.serviceOwners();
	if (destination.ticks) serviceRequest(destination);
	else if (entityCollision.search.ticks && (!collisionRequest.ticks || (s_frame & 1)))
		serviceRequest(entityCollision.search);
	else if (collisionRequest.ticks) serviceRequest(collisionRequest);
#ifdef SANOPENDREAS_DEBUG
	s_stats.sectorUs = timing::usSince(sectorT0);
#endif
	// Driving allows one new model per update to bound heap pressure.
	const bool fastDrive = player::driving();
	// Bias the existing queue without moving the collision window away from CJ.
	const bool scripted = automatic && sceneHint.frames > 0;
	if (scripted) {
		--sceneHint.frames;
		leadX = fmaxf(-48.f, fminf(48.f, sceneHint.x - x));
		leadY = fmaxf(-48.f, fminf(48.f, sceneHint.y - y));
	}
	leadDx = (int)(leadX * 16);
	leadDy = (int)(leadY * 16);
	if (!automatic || leadDx * leadDx + leadDy * leadDy < 16 * 16 || s_area || (!fastDrive && !scripted)) leadDx = leadDy = 0;
#ifdef SANOPENDREAS_PREDICTTEST
	if (disablePrediction) leadDx = leadDy = 0;
#endif
	u32 budget = UPDATE_US;
	if (s_boost) budget *= 3;
	else if (fastDrive) {
		budget /= 2;
		const u32 renderUs = timing::sectionUs(timing::SEC_3D);
		if (s_numWant && renderUs < 14000) budget += std::min<u32>(UPDATE_US / 2, 14000 - renderUs);
	}
	// Never treat a repeated frame as spare rendering time. Recover the
	// foreground first, then use a steady view to drain the visible queue.
	if (!s_boost && !s_area && !scripted && !cutscene::active() && s_renderedUs) {
		const bool steady = !(leadDx | leadDy) && s_steadyView;
		if (!s_groundFallback && (s_lastDrawFrame + 1 != s_frame || s_renderedUs > 32000)) {
			budget = std::min<u32>(budget, UPDATE_US / 2);
		} else if ((s_groundFallback || steady) && (s_numWant || job.owner) && s_renderedUs < 30000) {
			const u32 spare = 30000 - s_renderedUs;
			budget += std::min<u32>(spare, s_groundFallback ? 1500 : 750);
		}
	}
	// Give missing near-field collision a chance to allocate first. Keep
	// draining active jobs and allow periodic starts even on a long miss.
	int starts = fastDrive ? 1 : 2;
	if (!s_boost && (leadDx || leadDy) && fastDrive && !scripted && col::stats().missing) {
		// Count requests, not ticks: fixed frameskip can miss a tick modulus.
		if (s_numWant && ++s_blockedRequests < 4) starts = 0;
		else if (s_numWant) s_blockedRequests = 0;
	} else s_blockedRequests = 0;
	stream(budget, starts, leadDx, leadDy);
	if (s_boost) s_boost--;
	s_stats.updateUs = timing::usSince(t0);
	return true;
}

// After the HUD, only resume an existing GX job. Never issue a file
// read here. Leave time for the final allocation/copy and glFlush.
#ifdef SANOPENDREAS_ASMTEST
uint32_t extraUs, extraDone, extraFailed;
#endif
void finishFrame() {
#ifdef SANOPENDREAS_ASMTEST
	extraUs = extraDone = extraFailed = 0;
#endif
	if (!job.owner) return;
	const int line = REG_VCOUNT;
	// DS scanlines take ~63.5 us. Avoid VBlank itself and the last 48 lines.
	if (line >= 136) return;
	const u32 budget = std::min<u32>((144 - line) * 63, UPDATE_US);
	const u32 start = timing::ticks();
#ifdef SANOPENDREAS_ASMTEST
	const u32 done = compileCount, failed = compileFailures;
#endif
	finishLoad(*job.owner, start, budget);
	const u32 elapsed = timing::usSince(start);
	s_stats.updateUs += elapsed;
#ifdef SANOPENDREAS_ASMTEST
	extraUs = elapsed;
	extraDone = compileCount - done;
	extraFailed = compileFailures - failed;
#endif
}

int area() { return s_area; }
static void resetArea(int area) {
	resetRequests();
	s_door = nullptr;
	suspend();
	for (Sector& sc : s_sectors)
		if (sc.used) freeSector(sc);
	s_area = area;
	s_centerX = s_centerY = -9999;
	s_windowDirty = s_nearDirty = true;
	s_stats.drawn = s_stats.modelsReady = s_stats.modelsLoading = 0;
	memset(s_drawn, 0, sizeof s_drawn);
}

void setArea(int area) {
	if (area != s_area && area >= 0 && area <= 18) resetArea(area);
}

void resetForNewGame() {
	resetArea(0);
	// Keep the open index and seek cache. Restart the preload timer at the new spawn.
	s_preloadStep = 1;
}

void setExitFloor(uint16_t model) { s_exitFloor = model; }

bool animateDoorNear(float x, float y, float z, float angle) {
	s_doorAngle = angle * s_doorSign;
	if (s_door) return true;
	float best = 64.0f;
	for (const Sector& sc : s_sectors)
		for (int i = 0; sc.used && i < sc.count; i++) {
			const Inst& in = sc.inst[i];
			const float dx = in.pos[0] * (1.0f / 4096.0f) - x;
			const float dy = in.pos[1] * (1.0f / 4096.0f) - y;
			const float dz = in.pos[2] * (1.0f / 4096.0f) - z;
			const float d = dx * dx + dy * dy + dz * dz;
			if (d >= best) continue;
			const int slot = s_models[in.model].slotIndex();
			if (slot == NONE || s_slots[slot].state != SLOT_READY || !s_slots[slot].hingeDoor) continue;
			ds::WorldModel m;
			if (!readAt(s_hdr.modelsOffset + in.model * sizeof m, &m, sizeof m)) continue;
			bool door = false;
			for (int k = 0; k < 20 && m.name[k + 3]; k++)
				if ((m.name[k] | 32) == 'd' && (m.name[k + 1] | 32) == 'o' &&
				    (m.name[k + 2] | 32) == 'o' && (m.name[k + 3] | 32) == 'r') door = true;
			if (door) {
				best = d;
				s_door = &in;
				const s32* center = s_slots[slot].bounds.center;
				const int64_t cx = (int64_t)in.m[0] * center[0] + (int64_t)in.m[3] * center[1] + (int64_t)in.m[6] * center[2];
				const int64_t cy = (int64_t)in.m[2] * center[0] + (int64_t)in.m[5] * center[1] + (int64_t)in.m[8] * center[2];
				s_doorX = (in.pos[0] + (cx >> 12)) * (1.0f / 4096.0f);
				s_doorY = (in.pos[1] - (cy >> 12)) * (1.0f / 4096.0f);
				const float vx = s_doorX - in.pos[0] * (1.0f / 4096.0f);
				const float vy = s_doorY - in.pos[1] * (1.0f / 4096.0f);
				s_doorSign = ((x - s_doorX) * -vy + (y - s_doorY) * vx > 0) ? -1 : 1;
				s_doorAngle = angle * s_doorSign;
			}
		}
	return s_door != nullptr;
}

bool doorTarget(float& x, float& y) {
	if (!s_door) return false;
	x = s_doorX;
	y = s_doorY;
	return true;
}

void clearDoorAnimation() { s_door = nullptr; s_doorAngle = 0.0f; s_doorSign = 1; }

// The general preload threshold can be reached by distant roads and props.
// Before revealing a shop exit, load the actual pavement and facade around
// the player, including large blocks whose model origins are far away.
static bool queueExitModels(float x, float y, float z) {
	int count;
	const col::Near* near = col::nearInstances(count);
	if (!near) return false;
	const int32_t p[3] = { int32_t(x * 128), int32_t(y * 128), int32_t(z * 128) };
	bool ready = true;
	for (int i = 0; i < count; ++i) {
		const auto& n = near[i];
		int32_t gap = 0;
		for (int k = 0; k < 3; ++k)
			gap = std::max(gap, std::max(n.lo[k] - p[k], p[k] - n.hi[k]));
		if (gap > 6 * 128) continue;
		const auto& m = s_models[n.model];
		if (m.on != m.off) continue;
		const uint16_t slot = s_models[n.model].slotIndex();
		if (slot == NONE) addWant(n.model, -96 * 16 + (gap >> 3));
		else if (s_slots[slot].state == SLOT_READY || s_slots[slot].state == SLOT_FAILED) continue;
		ready = false;
	}
	return ready;
}

bool preloadAreaStep(float x, float y, float z, bool prioritizeExit, bool requireNearby) {
	if (!ready()) return false;
	s_frame++;
	s_readEvictions = 0;
	updateSectors(x, y, 8);
	scan(makeCam(x, y, z + 1.5f, 0.0f, 0.0f, false));
	const bool exitReady = !prioritizeExit || queueExitModels(x, y, z);
	stream(PRELOAD_US, 4);
	if (!exitReady) return false;
	int near = 0, loaded = 0;
	for (const Sector& sc : s_sectors)
		for (int i = 0; sc.used && i < sc.count; i++) {
			const Inst& in = sc.inst[i];
			const int32_t dx = (in.pos[0] >> 12) - (int)x;
			const int32_t dy = (in.pos[1] >> 12) - (int)y;
			const int32_t dz = (in.pos[2] >> 12) - (int)z;
			const int reach = 60 + (s_models[in.model].radius / 16 > 120 ? 120 : s_models[in.model].radius / 16);
			if (dx * dx + dy * dy + dz * dz > reach * reach) continue;
			near++;
			const int slot = s_models[in.model].slotIndex();
			if (slot != NONE && s_slots[slot].state == SLOT_READY) loaded++;
		}
	const int required = near < 4 ? near : near * 3 / 4 > 20 ? 20 : near * 3 / 4 > 4 ? near * 3 / 4 : 4;
	return !s_windowDirty && ((near > 0 && loaded >= required) ||
	                         (!requireNearby && s_stats.modelsReady >= 8 && s_stats.drawn > 0));
}

// ----------------------------------------------------------------------------
// Init / preload
// ----------------------------------------------------------------------------
static bool open() {
	s_file = fopen("game:/data/world.dwld", "rb");
	if (!s_file) return false;
	if (fread(&s_hdr, sizeof s_hdr, 1, s_file) != 1 || s_hdr.magic != DS_FOURCC('D', 'W', 'L', 'D') ||
	    (s_hdr.version != 6 && s_hdr.version != 7) || !s_hdr.numModels) {
		fclose(s_file);
		s_file = nullptr;
		return false;
	}
	s_looseMask=0;
	s_propCount=s_fallenCount=s_fallenMask=0;
	memset(s_lightModels,0xff,sizeof s_lightModels);
	s_models = (ModelLite*)mem::alloc(sizeof(ModelLite) * s_hdr.numModels, mem::TAG_WORLD);
	s_txds = (ds::WorldTxd*)mem::alloc(sizeof(ds::WorldTxd) * (s_hdr.numTxds ? s_hdr.numTxds : 1), mem::TAG_WORLD);
	s_slots = (Slot*)mem::zalloc(sizeof(Slot) * WORLD_MODEL_SLOTS, mem::TAG_WORLD);
	s_tex = (TexEntry*)mem::zalloc(sizeof(TexEntry) * WORLD_TEX_ENTRIES, mem::TAG_WORLD);
	s_vis = (Vis*)mem::alloc(sizeof(Vis) * WORLD_VISIBLE_MAX, mem::TAG_WORLD);
	if (!s_models || !s_txds || !s_slots || !s_tex || !s_vis) return false;
	// model records stream in 1 KB chunks; only draw distance/radius/time stay
	{
		mem::Scratch scratch;
		memset(s_scriptModels, 0xff, sizeof s_scriptModels);
		auto* names = (ScriptNames*)scratch.alloc(sizeof(ScriptNames));
		if (!names) return false;
		names->load();
		constexpr int CHUNK = 32;
		ds::WorldModel* wm = (ds::WorldModel*)scratch.alloc(sizeof(ds::WorldModel) * CHUNK);
		if (!wm || fseek(s_file, (long)s_hdr.modelsOffset, SEEK_SET)) return false;
		for (int i = 0; i < s_hdr.numModels; i += CHUNK) {
			const int n = s_hdr.numModels - i < CHUNK ? s_hdr.numModels - i : CHUNK;
			if (fread(wm, sizeof *wm, n, s_file) != (size_t)n) return false;
			for (int k = 0; k < n; k++) {
				char name[sizeof wm[k].name + 1];
				memcpy(name, wm[k].name, sizeof wm[k].name);
				name[sizeof wm[k].name] = 0;
				names->bind(name, i + k);
				const int limit=roadprops::limit(name);
				if (limit && s_propCount<std::size(s_propTypes))
					s_propTypes[s_propCount++]={uint16_t(i+k),uint16_t(limit)};
				for (unsigned j=0;j<6;++j) if (!strcmp(name,lightNames[j])) s_lightModels[j]=i+k;
				s_models[i + k] = { wm[k].drawDist, wm[k].radius, wm[k].timeOn, wm[k].timeOff,
				                    limit ? uint8_t(0) : detailKind(name), NEVER_LOADED };
			}
		}
	}
	if (s_hdr.numTxds && fread(s_txds, sizeof(ds::WorldTxd), s_hdr.numTxds, s_file) != s_hdr.numTxds) return false;
	s_ids = fopen("game:/data/world.dids","rb");
	if (s_ids) {
		ds::WorldIdHeader h{};
		if (fread(&h,sizeof h,1,s_ids)!=1 || h.magic!=ds::WORLD_ID_MAGIC ||
		    h.version!=ds::WORLD_ID_VERSION || h.models!=s_hdr.numModels || h.entries>65536) {
			fclose(s_ids);
			s_ids=nullptr;
		} else s_idCount=h.entries;
	}
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++) s_slots[i].model = NONE;
	return true;
}

bool openIndex() {
	if (s_preloadStep) return true;
	s_preloadStep = 1;
	if (!open()) {
		hud::log("\x1b[33mworld.dwld missing: placeholder ground\x1b[39m");
		s_preloadStep = 2;
		return true;
	}
	openGx();
	if (fs::initLookupCache(s_file, 8 * 1024) != 0)
		hud::log("world.dwld: seek cache unavailable");
	hud::log("world: %u models %u inst %ux%u sectors", s_hdr.numModels, (unsigned)s_hdr.numInstances,
	         s_hdr.gridW, s_hdr.gridH);
	return true;
}

bool initStep() {
	if (s_preloadStep == 2 || !ready()) return true;
	if (s_preloadStep == 1) {
		s_preloadStep = 3;
		s_preloadT0 = timing::vblanks();
		return false;
	}
	// CStreaming::LoadScene: everything within the view around the player,
	// without frustum culling, before the first in-game frame
	const float px = player::g.x, py = player::g.y;
	s_frame++;
	s_readEvictions = 0;
	updateSectors(px, py, 64);
	scan(makeCam(px, py, player::g.z + 2.0f, 0.0f, 0.0f, false));
	const bool idle = s_numWant == 0;
	stream(PRELOAD_US, 4);
	bool pending = false;
	for (int i = 0; i < WORLD_MODEL_SLOTS && !pending; i++)
		pending = s_slots[i].state == SLOT_LOADING || s_slots[i].state == SLOT_READING;
	pending |= s_stageBytes != 0;
	if ((idle && !pending) || timing::vblanks() - s_preloadT0 > PRELOAD_MAX_VBLANKS) {
		hud::log("world preload: %u models, %u tex %uK, lists %uK", s_stats.modelsReady, s_stats.textures,
		         (unsigned)(s_texVram >> 10), (unsigned)(s_listBytes >> 10));
		s_preloadStep = 2;
		return true;
	}
	return false;
}

// A fragmented list only helps a contiguous request if one of its blocks
// can make a large enough hole. Scene tiles do not belong to STREAM.
static bool fitsAfterRelease(const Slot& s, uint32_t bytes) {
	if (!s.segmented) return mem::reclaimable(s.list) >= bytes;
	if (s_area == 14) return false;
	for (auto* b = reinterpret_cast<ListBlock*>(s.list); b; b = b->next)
		if (mem::reclaimable(b) >= bytes) return true;
	return false;
}

bool releaseRam(uint32_t bytes, bool critical, bool entity) {
	critical = critical || cutscene::active();
	if (!ready()) return false;
	bool freed = false;
	while ((critical || s_readEvictions < MAX_READ_EVICTIONS) && mem::stats(mem::REGION_STREAM).largestFree < bytes) {
		int slot = lruSlot();   // prefer undrawn slots first
		if (slot < 0) {
			// Only essential allocations may displace the visible set.
			if (!critical && !entity) break;
			bool fits = false;
			int32_t farthest = INT_MIN;
			for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
				const Slot& s = s_slots[i];
				if (s.state != SLOT_READY || std::find(std::begin(s_pins),std::end(s_pins),s.model+1) != std::end(s_pins)) continue;
				// A scripted collision request can displace one fitting
				// visible list per attempt, excluding foreground surfaces.
				if (entity && (s_models[s.model].detail & (SURFACE | FRONT | TERMINAL))) continue;
				const int priority = s.priority - ((s_models[s.model].detail & (SURFACE | FRONT | TERMINAL)) ? 48 * 16 : 0);
				if (fits && priority <= farthest) continue;
				const bool enough = fitsAfterRelease(s, bytes);
				if (entity && !enough) continue;
				if ((enough && !fits) || (enough == fits && priority > farthest)) {
					fits = enough;
					farthest = priority;
					slot = i;
				}
			}
		}
		if (slot < 0) break;
		freeSlot(s_slots[slot]);
		if (!critical) ++s_readEvictions;
		freed = true;
		if (entity) break;
	}
	return freed;
}

void suspend() { clearView(nullptr); }

static void clearView(const SceneSearch* keep) {
	sceneHint = {};
	if (!ready()) return;
	dropPrediction();
	leadDx = leadDy = 0;
	s_exitFloor = NONE;
	s_renderedUs = 0;
	s_groundFallback = s_steadyView = s_previousDraw = false;
	s_blockedRequests = 0;
	s_boost = 90;
	memset(s_deferred, 0, sizeof s_deferred);
	// A long teleport normally discards the complete view. Preserve only the
	// requested destination models and their referenced textures on arrival.
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
		auto& slot = s_slots[i];
		if (slot.state == SLOT_FREE) continue;
		if (keep && slot.state == SLOT_READY && keep->contains(slot.model)) continue;
		freeSlot(slot);
	}
	for (int i = 0; i < WORLD_TEX_ENTRIES; i++)
		if (s_tex[i].state != TEX_FREE && (!keep || !s_tex[i].refs)) freeTex(s_tex[i]);
	for (TxdDir& d : s_dirs) {
		mem::free(d.e);
		d = {};
	}
}

// ----------------------------------------------------------------------------
// Draw
// ----------------------------------------------------------------------------
// Cover missing road sections with the actual walkable COL triangles.
// No plane beneath the map: bridges retain their slope and height, and
// holes in the collision mesh remain open. Never overlay a ready LOD.
#ifdef SANOPENDREAS_PREDICTTEST
uint32_t patchFrames;
#endif
static int drawGround(int32_t ox, int32_t oy, int32_t oz, int budget) {
	const int cap = std::min(budget, 80);
	int faces = 0;
	for (int i = 0; i < s_numGround && faces < cap; ++i) {
		const Inst& in = *s_ground[i];
		const uint16_t lod = in.linkedModel < s_hdr.numModels ? s_models[in.linkedModel].slotIndex() : NONE;
		if (lod != NONE && s_slots[lod].state == SLOT_READY) continue;
		const col::Model* m = col::residentModel(in.model);
		if (!m || !m->numFaces) continue;
		// GL basis in the sector, collision vertices in local 1/128 m.
		const int32_t dx = (ox - in.pos[0]) >> 5, dy = (oz - in.pos[2]) >> 5, dz = (in.pos[1] - oy) >> 5;
		int32_t lo[3], hi[3];
		for (int k = 0; k < 3; ++k) {
			const int16_t* row = in.m + k * 3;
			const int32_t local = (dx * row[0] + dy * row[1] + dz * row[2]) >> 12;
			lo[k] = local - 24 * 128;
			hi[k] = local + 24 * 128;
		}
		bool started = false;
		col::internal::forFaces<true>(m, col::internal::view(m), lo, hi, [&](const col::Face& f, const int16_t* const tri[3]) {
			const int nz = f.n[0] * in.m[1] + f.n[1] * in.m[4] + f.n[2] * in.m[7];
			if (nz < col::internal::WALL_NZ * 4096) return true;
			if (!started) {
				if (!faces) {
					u8 r, g, b;
					timecycle::worldLight(r, g, b);
					glBindTexture(GL_TEXTURE_2D, 0);
					glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG);
					glColor(RGB15(r >> 4, g >> 4, b >> 4));
				}
				MATRIX_RESTORE = VIEW_SLOT;
				const int32_t origin[] = {ox, oy, oz};
				worldSubmitMatrix(&MATRIX_MULT4x3, &in, 5, origin);
				glBegin(GL_TRIANGLES);
				started = true;
			}
			gxGroundFace(&GFX_VERTEX16, tri);
			return ++faces < cap;
		});
		if (started) glEnd();
	}
#ifdef SANOPENDREAS_PREDICTTEST
	patchFrames += faces != 0;
#endif
	return faces;
}

void draw(const DrawView& v) {
	if (!ready() || !dbg::opts.world) return;
	// Alpha blending is frame-wide. Keep map shadows consistent when
	// a translucent script effect appears or disappears.
	video::setBlend(true);
	const u32 t0 = timing::ticks();
	Cam cam = makeCam(v.eyeX, v.eyeY, v.eyeZ, v.yaw, v.pitch, true);
	// Script zoom changes the frustum. Keep the chase camera's precomputed
	// coefficients on the ordinary path.
	if (fabsf(v.tanHalfX - 0.7698f) > 0.0001f) {
		const float tx = v.tanHalfX, ty = tx * 0.75f;
		cam.tanX = (int16_t)(tx * 4096);
		cam.tanY = (int16_t)(ty * 4096);
		cam.secX = (int16_t)(sqrtf(1.f + tx*tx) * 4096);
		cam.secY = (int16_t)(sqrtf(1.f + ty*ty) * 4096);
	}
	scan(cam);
	s_stats.scanUs = timing::usSince(t0);

	worldSortVisible(s_vis, s_numVis);
	memset(s_drawn, 0, sizeof s_drawn);
	if (++s_hdGen == 0) {   // wrapped: stale entries could match generation 1 again
		memset(s_hdDrawn, 0, sizeof s_hdDrawn);
		s_hdGen = 1;
	}

	const int32_t ox = (int32_t)(v.originX * 4096.0f), oy = (int32_t)(v.originY * 4096.0f),
	              oz = (int32_t)(v.originZ * 4096.0f);
	const int32_t origin[] = {ox, oy, oz};
	int polys = 0;
	glGetInt(GL_GET_POLYGON_RAM_COUNT, &polys);
	s_stats.polysBefore = (uint16_t)polys;
	const int maxBudget = cutscene::active() ? 2000 : dbg::opts.worldPolys;
	const int budget = maxBudget < 2048 - 32 - v.pedReserve ?
	                   maxBudget : 2048 - 32 - v.pedReserve;
	uint16_t drawn = 0, dropped = 0;
	glStoreMatrix(VIEW_SLOT);
	// A triangle occupies at most one slot. Only synchronise with the
	// geometry engine if that upper bound could change the budget decision.
	int uncounted = s_numGround ? drawGround(ox, oy, oz, budget - polys - 64) : 0;
	s_groundFallback = uncounted != 0;
	s_steadyView = s_cached >= 0 && s_viewValid;
	for (int i = 0; i < s_numVis; ++i) {
		const Vis& vi = s_vis[i];
		const Inst& in = *vi.inst;
		const auto* prop=s_fallenMask ? fallen(in) : nullptr;
		const unsigned age=prop ? timing::vblanks()-prop->start : 0;
		if (age>=180) continue;
		const bool lod = (in.lodSwitch & 0x8000) != 0;
		if (lod && in.linkedModel != NONE && hdDrawnFor(in)) continue;
		// Only READY instances are admitted. Streaming cannot evict them during draw.
		Slot& s = s_slots[s_models[in.model].slot];
		const unsigned flags = vi.rank >> 29;
		int margin = NEW_MARGIN;
		if (lod && in.linkedModel < s_hdr.numModels && !(flags & (Vis::Retained | Vis::Inside))) {
			if (!legacyLod && s.tris <= 96) margin = 48;
			else {
				const uint16_t hd = s_models[in.linkedModel].slotIndex();
				if (hd != NONE && s_slots[hd].state == SLOT_READY) margin = 96;
			}
		}
		const int limit = worldPolygonLimit(budget, s.tris, flags, margin);
		if (uncounted && polys + uncounted > limit) {
			glGetInt(GL_GET_POLYGON_RAM_COUNT, &polys);
			uncounted = 0;
		}
		if (polys > limit) {
			dropped++;
			if (flags & Vis::Retained) s_stats.budgetPops++;
			continue;
		}
		s.lastUse = s_frame;
		const int e = s.scaleExp;
		MATRIX_RESTORE = VIEW_SLOT;
		if (prop) {
			Inst tilted=in;
			tiltProp(tilted,*prop,age);
			worldSubmitMatrix(&MATRIX_MULT4x3, &tilted, e, origin);
		} else if (const auto* g=shutter(in); g && g->lift) {
			if (g->lift==scm::Garage::Travel) continue;
			Inst raised=in;
			raised.pos[2]+=(g->top-g->bottom)*512*g->lift/scm::Garage::Travel;
			worldSubmitMatrix(&MATRIX_MULT4x3,&raised,e,origin);
		} else if (&in == s_door && s_doorAngle != 0.0f) {
			const int32_t cs = cosLerp((int)(s_doorAngle * (32768.0f / 360.0f)));
			const int32_t sn = sinLerp((int)(s_doorAngle * (32768.0f / 360.0f)));
			worldDoorMatrix(&MATRIX_MULT4x3, &in, e, origin, cs, sn);
		} else {
			worldSubmitMatrix(&MATRIX_MULT4x3, &in, e, origin);
		}
		// Change only light 0 colour, never mutate a shared display list.
		if (flags & Vis::Scorched) GFX_LIGHT_COLOR=RGB15(6,5,4);
		gxSubmitWorld(s.list, s.segmented, &DMA_SRC(0), DMA_FIFO);
		if (flags & Vis::Scorched) GFX_LIGHT_COLOR=v.worldLight;
		markDrawn(vi.inst);
		if (!lod && in.linkedModel != NONE) markHdDrawn(in);
		drawn++;
		uncounted += s.tris;
	}
	if (uncounted) glGetInt(GL_GET_POLYGON_RAM_COUNT, &polys);
	MATRIX_RESTORE = VIEW_SLOT;
	// the lists wrote the texture registers behind libnds' back: leave both in
	// the "no texture" state glBindTexture expects
	GFX_TEX_FORMAT = 0;
	GFX_PAL_FORMAT = 0;
	glBindTexture(0, 0);
#ifdef SANOPENDREAS_PREDICTTEST
	for (int i = 0; i < probeCount; ++i) {
		const Inst& in = *lodProbe[i];
		const auto ready = [](uint16_t model) {
			const uint16_t slot = s_models[model].slotIndex();
			return slot != NONE && s_slots[slot].state == SLOT_READY;
		};
		++lodSamples;
		lodMissing += !ready(in.model) && !ready(in.linkedModel);
		const bool drawnLod = wasDrawn(&in);
		lodDraws += drawnLod;
		const bool gap = !drawnLod && !hdDrawnFor(in);
		lodGaps += gap;
		if (s_models[in.linkedModel].detail & SURFACE) {
			++roadSamples;
			roadGaps += gap;
			roadMissing += !ready(in.model) && !ready(in.linkedModel);
		}
	}
#endif
	s_lastDrawFrame = s_frame;
	s_stats.drawn = drawn;
	s_stats.culledBudget = dropped;
	s_stats.polysAfter = (uint16_t)polys;
	s_stats.drawUs = timing::usSince(t0);
}

}
