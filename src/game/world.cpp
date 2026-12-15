#include "game/world.h"
#include "game/scm_ipl.h"
#include "game/scm_host.h"

#include <algorithm>
#include <limits.h>
#include <math.h>
#include <nds.h>
#include <new>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "assets/ds_formats.h"
#include "assets/model.h"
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
#include "render/gxlist.h"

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

struct ModelLite { uint16_t drawDist, radius; uint8_t on, off, loaded, detail; };

enum : uint8_t { DETAIL_WIRES = 1, DETAIL_CLUTTER = 2, DETAIL_POLES = 4, SURFACE = 8, SPRAY_DOOR = 16, TERMINAL = 32, FRONT = 64 };

static bool starts(const char* name, const char* prefix) {
	return strncmp(name, prefix, strlen(prefix)) == 0;
}

static uint8_t detailKind(const char* name) {
	if (!strcmp(name, "airport_int2")) return TERMINAL;
	if (!strcmp(name, "airport_front")) return FRONT;
	// Stock type-5 IPL entrances. Shared door models are matched by position at runtime.
	static const char* const doors[] = {
		"vgsespdr01", "vgwspry1", "spraydoor_law2", "lawnspraydoor1", "laespraydoor1",
		"cxf_spraydoor1", "ce_spraydoor1", "modshopdoor1_sfs", "sprayshpdr2_sfse", "spdr_sfw"
	};
	for (auto door : doors) if (!strcasecmp(name, door)) return SPRAY_DOOR;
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
	uint8_t hingeDoor;
	uint16_t tris;
	uint16_t txd;
	uint8_t interior;
	bool segmented;
	u32* list;
	uint32_t listBytes;
	void* blob;               // DMDL while LOADING
	mdl::Model* view;         // parsed view while LOADING
	uint32_t readOffset, readSize, readDone;
	uint32_t lastUse;
	int32_t priority;         // distance to closest visible instance while loading
	int32_t boundCenter[3];   // model-space SA, 20.12
	int32_t boundRadius;      // model-space, 1/16 m
	uint16_t tex[MAX_MODEL_TEX];
};

enum : uint8_t { TEX_FREE, TEX_QUEUED, TEX_STAGED, TEX_READY, TEX_FAILED };
struct TexEntry {
	uint32_t nameHash;
	uint16_t txd, refs;
	uint8_t state, hasPal, pad[2];
	tex::Texture* t;
	uint32_t param, pal;      // TEXIMAGE_PARAM (+ repeat) and PLTT_BASE for the lists
	void* staging;            // DTEX waiting for the vblank
	uint32_t lastUse;
	uint32_t offset, size;    // DSPK payload to read when this texture is needed
};

using Inst = Instance;
static_assert(sizeof(Inst) == sizeof(ds::WorldInstance));

struct Sector {
	int16_t sx, sy;
	uint16_t count;
	uint8_t used, ipls;
	Inst* inst;
	int32_t c[3];             // bounding sphere of every instance + model radius, 1/16 m
	int32_t reach;
};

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
static uint16_t* s_slotOf;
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
struct Vis { const Inst* inst; uint16_t slot; uint8_t wasDrawn, inside; int8_t tier; bool scorched; int32_t key; };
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

int scriptModel(int model) {
	if (model >= 0 || model <= -512) return -1;
	const auto index = s_scriptModels[-model];
	return index < s_hdr.numModels ? index : -1;
}

static void invalidateGeometry();
static bool s_movingGates;
static bool replacedGate(const Instance& in) {
	if (s_movingGates && (in.model==s_scriptModels[24] || in.model==s_scriptModels[25])) return true;
	return (s_models[in.model].detail & SPRAY_DOOR) &&
	       scm_host::garages().openDoorAt(in.pos[0] >> 9, in.pos[1] >> 9, in.pos[2] >> 9);
}

void syncObjects() {
	const bool gates=scm_host::vm().events.pairThread>=0;
	const bool doorsChanged = scm_host::garages().updateDoors((int)(player::g.x * 8), (int)(player::g.y * 8));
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
		const int model = o.used && (!o.mapOwner || o.collision) ? scriptModel(o.model) : -1;
		const bool active = model >= 0 && o.health && (o.area == s_area || o.area == 13);
		const bool solid = active && !o.detail && o.collision && o.parent == scm::Parent::None && (!o.dynamic || o.frozen);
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
				const int slot = s_slotOf[linked];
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

#ifdef GTASADS_SCMOBJECTTEST
bool objectReady(int h) {
	if (!scm_host::host().objects.get(h) || !s_props[h-1].visible) return false;
	const int slot = s_slotOf[s_props[h-1].in.model];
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
#ifdef GTASADS_PREDICTTEST
u32 textureHits, textureReuses, textureEvictions, textureRetries, textureFailures;
u32 textureUploadTotal, textureUploadPeak;
#endif
// Skip empty upload windows without reading every texture slot.
static u32 s_stageBytes;
static constexpr u32 STAGE_BYTES = 32 * 1024;
#ifdef GTASADS_PREDICTTEST
bool textureStateValid() {
	u32 staged = 0, vram = 0;
	for (unsigned i = 0; i < WORLD_TEX_ENTRIES; ++i) {
		const TexEntry& t = s_tex[i];
		if ((t.state == TEX_STAGED) != !!t.staging) return false;
		if (t.staging) staged += t.size;
		if (t.t) vram += t.t->vramBytes;
	}
	return staged == s_stageBytes && vram == s_texVram;
}
#endif

static void freeTex(TexEntry& t) {
	if (t.state == TEX_STAGED) s_stageBytes -= t.size;
	if (t.t) {
#ifdef GTASADS_PREDICTTEST
		++textureEvictions;
#endif
		s_texVram -= t.t->vramBytes;
		tex::unload(t.t);
	}
	mem::free(t.staging);
	t = {};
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
	int best = -1;
	for (int i = 0; i < WORLD_TEX_ENTRIES; i++) {
		const TexEntry& t = s_tex[i];
		if (t.state == TEX_READY && !t.refs && (best < 0 || t.lastUse < s_tex[best].lastUse)) best = i;
	}
	return best;
}

bool evictTexture() {
	const int v = s_tex ? lruTex() : -1;
	if (v < 0) return false;
	freeTex(s_tex[v]);
	return true;
}

static int newTexEntry() {
	for (int i = 0; i < WORLD_TEX_ENTRIES; i++)
		if (s_tex[i].state == TEX_FREE) return i;
	int v = lruTex();
	if (v < 0) {
		const int slot = lruSlot();
		if (slot >= 0) freeSlot(s_slots[slot]);
		for (int i = 0; i < WORLD_TEX_ENTRIES; i++)
			if (s_tex[i].state == TEX_FREE) return i;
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
		for (int i = 0; i < WORLD_TEX_ENTRIES; i++)
			if (s_tex[i].state != TEX_FREE && s_tex[i].txd == t && s_tex[i].nameHash == h) {
#ifdef GTASADS_PREDICTTEST
				++textureHits;
				textureReuses += !s_tex[i].refs;
#endif
				s_tex[i].refs++;
				return (uint16_t)i;
			}
		const TxdDir* d = txdDir(t);
		if (!d) continue;
		for (int k = 0; k < d->count; k++) {
			if (strcasecmp(d->e[k].name, name)) continue;
			const int i = newTexEntry();
			if (i < 0) return TEX_BUSY;
			TexEntry& te = s_tex[i];
			te = {};
			te.nameHash = h;
			te.txd = (uint16_t)t;
			te.refs = 1;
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
#ifdef GTASADS_DEBUG
		s_stats.uploadUs = 0;
#endif
		return;
	}
#ifdef GTASADS_DEBUG
	const u32 uploadT0 = timing::ticks();
#endif
	u32 spent = 0;
	for (int i = 0; i < WORLD_TEX_ENTRIES && s_stageBytes && spent < UPLOAD_BYTES; i++) {
		TexEntry& te = s_tex[i];
		if (te.state != TEX_STAGED) continue;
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
#ifdef GTASADS_PREDICTTEST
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
		mem::free(te.staging);
		te.staging = nullptr;
		s_stageBytes -= te.size;
		spent += bytes;
		s_stats.uploads++;
		if (!t) {
#ifdef GTASADS_PREDICTTEST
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
#ifdef GTASADS_DEBUG
	s_stats.uploadUs = timing::usSince(uploadT0);
#ifdef GTASADS_PREDICTTEST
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
struct ListBlock;
struct CompileJob {
	u32 words{}, copied{}, evictions{};
	ListBlock* tail{};
	Slot* owner{};
	int atom{}, vertex{}, material{};
	int frameIndex = -1;
	s32 frame[12]{};
	bool translate{};
	uint32_t index{}, tris{}, numIdx{}, numMats{};
	s32 maxAbs = 1;
	s32 lo[3] = { INT_MAX, INT_MAX, INT_MAX }, hi[3] = { INT_MIN, INT_MIN, INT_MIN };
	bool triangles{}, heap{}, chunked{};
	u32 lastCol{}, *buf{};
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
struct ListBlock {
	ListBlock* next;
	u32* words() { return reinterpret_cast<u32*>(this + 1); }
};

static void freeBlocks(ListBlock* b) {
	while (b) {
		ListBlock* next = b->next;
		if (s_area != 14 || !radar::releaseSceneTile(b)) mem::free(b);
		b = next;
	}
}

static void sendList(const Slot& s) {
	if (!s.segmented) {
		gx::callList(s.list);
		return;
	}
	// FIFO state persists across DMA transfers. No matrix or other GX
	// commands may be inserted between blocks of the same stream.
	for (auto* b = reinterpret_cast<ListBlock*>(s.list); b; b = b->next)
		gx::callList(b->words());
}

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
	if (s.model < s_hdr.numModels) s_slotOf[s.model] = NONE;
	s = {};
}

// Oldest stale slot outside the last submitted view, breaking ties by distance.
static int lruSlot() {
	int best = -1;
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
		const Slot& s = s_slots[i];
		if (s.state == SLOT_READY && s.lastUse == s_lastDrawFrame) continue;
		if (s.state == SLOT_READY && s_frame - s.lastUse <= 3 && s.priority < 64 * 16 &&
		    s_steadyView) continue;
		if ((s.state == SLOT_READY || s.state == SLOT_FAILED) && s_frame - s.lastUse > 1) {
			if (best < 0 || s.lastUse < s_slots[best].lastUse ||
			    (s.lastUse == s_slots[best].lastUse && s.priority > s_slots[best].priority))
				best = i;
		}
	}
	return best;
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

struct ModelSource {
	u32 offset, size;
	uint16_t txd;
	bool interior;
	Pack& pack() const { return interior ? streaming::g_interiors : streaming::g_models; }
};

static bool findSource(uint16_t model, ModelSource& source) {
	ds::WorldModel wm;
	if (!readAt(s_hdr.modelsOffset + model * sizeof wm, &wm, sizeof wm)) return false;
	char name[32];
	snprintf(name, sizeof name, "%.24s.dff", wm.name);
	source.interior = (wm.flags & 0x80000000u) != 0;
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
#ifdef GTASADS_PREDICTTEST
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
	if (index < 0) return false;
	const int slot = s_slotOf[index];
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
	int si = -1;
	for (int i = 0; i < WORLD_MODEL_SLOTS && si < 0; i++)
		if (s_slots[i].state == SLOT_FREE) si = i;
	if (si < 0 && (si = lruSlot()) >= 0) freeSlot(s_slots[si]);
	if (si < 0) return false;
	Slot& s = s_slots[si];
	s = {};
	s.model = model;
	s.state = SLOT_FAILED;
	s.lastUse = s_frame;
	s.priority = priority;
	s_slotOf[model] = (uint16_t)si;
	s_stats.loads++;
	if (s_models[model].loaded) s_stats.reloads++;
	s_models[model].loaded = 1;

	ModelSource source{};
	if (hit) {
		source = ahead.source;
		s.blob = ahead.data;
		scratchSource = &s;
	} else {
		if (!findSource(model, source)) return true;
		// Keep a short-lived road source out of the fragmented model heap.
		if (priority < 0 && !scratchSource && !ahead.data && !job.buf && source.size <= 24 * 1024) {
			s.blob = mem::reserveScratchTail(source.size);
			if (s.blob) scratchSource = &s;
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
	s.readOffset = source.offset;
	s.readSize = source.size;
	s.txd = source.txd;
	s.interior = source.interior;
	if (hit) {
		s.readDone = ahead.bytes;
#ifdef GTASADS_ASMTEST
		++s_stats.predictedUsed;
		s_stats.predictedReady += ahead.bytes == source.size;
		s_stats.predictedBytes += ahead.bytes;
#endif
		ahead = {}; // ownership passes to the slot until releaseSource
	}
	s.state = SLOT_READING;
	return true;
}

static bool finishRead(Slot& s) {
	s.view = mdl::load(s.blob);
	if (!s.view) {
		freeSlot(s);
		return false;
	}
	for (int g = 0; g < s.view->numGeoms; g++) {
		const mdl::Geometry& geo = s.view->geoms[g];
		for (int mi = 0; mi < geo.h->numMaterials; mi++) {
			const char* tn = geo.mats[mi].texture;
			if (!tn[0] || s.txd == NONE || s.numTex >= MAX_MODEL_TEX) continue;
			const uint32_t h = ds::fnv1a(tn);
			bool dup = false;
			for (int k = 0; k < s.numTex && !dup; k++) dup = s.tex[k] != NONE && s_tex[s.tex[k]].nameHash == h;
			if (!dup) {
				const uint16_t ti = requestTex(s.txd, tn, h);
				if (ti == TEX_BUSY) {
					freeSlot(s);
					return false;
				}
				s.tex[s.numTex++] = ti;
			}
		}
	}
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
#if defined(ARM9)
	u32 pair;
	memcpy(&pair, uv, sizeof pair);
	s32 x, y;
	asm("smulwb %0, %2, %4\n\t"
	    "smulwt %1, %3, %4"
	    : "=&r"(x), "=&r"(y) : "r"(scaleU), "r"(scaleV), "r"(pair));
	u = x;
	v = y;
#else
	u = ((int64_t)uv[0] * scaleU) >> 16;
	v = ((int64_t)uv[1] * scaleV) >> 16;
#endif
}

static inline s32 posAt(const mdl::Geometry& g, int v, int k) {
	const int pe = g.h->posExp;
	return g.h->offset[k] + (pe >= 0 ? (s32)g.pos[v][k] * (1 << pe) : (s32)g.pos[v][k] >> -pe);
}

static bool translationOnly(const s32 mat[12]) {
	return mat[0] == 4096 && mat[4] == 4096 && mat[8] == 4096 &&
	       !(mat[1] | mat[2] | mat[3] | mat[5] | mat[6] | mat[7]);
}

// One Q12 shift after the full signed dot product, including for negative positions.
template<class T>
static inline s32 rotateAxis(s32 x, s32 y, s32 z, const T* column) {
#if defined(ARM9)
	u32 lo, hi;
	asm("smull %0, %1, %2, %3\n\t"
	    "smlal %0, %1, %4, %5\n\t"
	    "smlal %0, %1, %6, %7"
	    : "=&r"(lo), "=&r"(hi)
	    : "r"(x), "r"((s32)column[0]), "r"(y), "r"((s32)column[3]), "r"(z), "r"((s32)column[6]));
	return (s32)((lo >> 12) | (hi << 20));
#else
	return (s32)(((int64_t)x * column[0] + (int64_t)y * column[3] + (int64_t)z * column[6]) >> 12);
#endif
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
		for (int r = 0; r < 12; r += 3) {
			const s32 x = out[r], y = out[r + 1], z = out[r + 2];
			for (int c = 0; c < 3; ++c)
				out[r + c] = rotateAxis(x, y, z, parent.rot + c);
		}
		for (int c = 0; c < 3; ++c) out[9 + c] += parent.pos[c];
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
static ITCM_CODE __attribute__((noinline)) void atomicPos(const mdl::Geometry& g, int v,
                                                        const s32 mat[12], bool translate, s32 out[3]) {
	const s32 x = posAt(g, v, 0), y = posAt(g, v, 1), z = posAt(g, v, 2);
	if (translate) {
		out[0] = x + mat[9];
		out[1] = y + mat[10];
		out[2] = z + mat[11];
	} else {
		out[0] = rotateAxis(x, y, z, mat) + mat[9];
		out[1] = rotateAxis(x, y, z, mat + 1) + mat[10];
		out[2] = rotateAxis(x, y, z, mat + 2) + mat[11];
	}
}

#ifdef GTASADS_ASMTEST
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
		gx::VertexState state{1, 2, 3, true};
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
		else old.cmd(gx::CMD_VTX_16, xy, (u16)z);
		state.emitPrelit(fast, x, y, z, mask & 16, 0x12345678, colour, last);
		const u32 n = old.finish();
		errors += fast.finish() != n || test[cap] != 0xDEADBEEF ||
		          (n && (last != colour || memcmp(ref, test, n * sizeof(u32))));
		++cases;
	}
	fprintf(out, "prelit errors=%u/%u\n", errors, cases);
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

void atomicPosTest(FILE* out) {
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
}
#endif

// For [a,b,c,d] the GE draws (a,b,c) then (c,b,d). Rotate the
// first face cyclically to expose a reversed edge in the next face.
// Keep this lookahead outside the limited ITCM used by compile and scan.
static __attribute__((noinline)) int stripPair(int vi[4], const uint16_t* next, int nv) {
	for (int r = 0; r < 3; ++r) {
		const int b = vi[(r + 1) % 3], c = vi[(r + 2) % 3];
		if (b == c || vi[r] == b || vi[r] == c) continue;
		for (int j = 0; j < 3; ++j) {
			if (next[j] != c || next[(j + 1) % 3] != b) continue;
			const int d = next[(j + 2) % 3];
			if (d >= nv || d == b || d == c || d == vi[r]) return -1;
			vi[3] = d;
			return r;
		}
	}
	return -1;
}

// DMDL -> one packed GX list for the whole model. World lighting without a
// per-vertex CPU pass: each vertex colour (prelit * material colour) is sent
// as the AMBIENT material colour followed by a constant NORMAL; with diffuse,
// specular and emission at 0 the GE outputs ambient * light0 colour, and
// light0 = timecycle world light is set once per frame. DIF_AMB + NORMAL are
// only emitted when the colour changes. Texture registers are baked in
// (repeat on), so the textures must stay put while the list lives.
enum class Build { Pending, Done, Failed };

static Build failCompile(Slot& s, int reason, u32 bytes) {
	s.readDone = reason == 2 ? UINT_MAX : bytes;
#ifdef GTASADS_DEBUG
	s_stats.compileFailModel = s.model;
	s_stats.compileFailReason = reason;
	s_stats.compileFailBytes = bytes;
#endif
	return Build::Failed;
}

// Large airport shells exceed scratch and cannot coexist with a second
// full-size staging list in the DS heap. Build one FIFO block at a time.
static constexpr u32 CHUNK_WORDS = 2047;
static Build prepareList(Slot& s, u32 start, u32 budget) {
	const mdl::Model* m = s.view;
	auto& lo = job.lo;
	auto& hi = job.hi;
	auto& maxAbs = job.maxAbs;
	for (int& a = job.atom; a < m->numAtomics; ++a) {
		const ds::ModelAtomic& atom = m->atomics[a];
		if (atom.geometry >= m->numGeoms) continue;
		const mdl::Geometry& geo = m->geoms[atom.geometry];
		const s32* mat = compileFrame(*m, atom.frame);
		const bool translate = job.translate;
		for (int& v = job.vertex; v < geo.h->numVerts;) {
			s32 xyz[3];
			atomicPos(geo, v, mat, translate, xyz);
			for (int k = 0; k < 3; k++) {
				const s32 value = xyz[k];
				if (value < lo[k]) lo[k] = value;
				if (value > hi[k]) hi[k] = value;
				const s32 extent = iabs(value);
				if (extent > maxAbs) maxAbs = extent;
			}
			if (!(++v & 63) && timing::usSince(start) >= budget) return Build::Pending;
		}
		job.vertex = 0;
		job.numIdx += geo.h->numIndices;
		job.numMats += geo.h->numMaterials;
		if (a + 1 < m->numAtomics && timing::usSince(start) >= budget) {
			++a;
			return Build::Pending;
		}
	}
	s32 half[3] = {};
	for (int k = 0; k < 3; k++)
		if (lo[k] <= hi[k]) {
			s.boundCenter[k] = lo[k] + (hi[k] - lo[k]) / 2;
			half[k] = (hi[k] - lo[k] + 511) >> 9;
		}
	s.hingeDoor = lo[0] <= hi[0] && lo[1] <= hi[1] &&
	              hi[0] - lo[0] > 2048 && hi[1] - lo[1] < 2048 &&
	              (iabs(lo[0]) < 1024 || iabs(hi[0]) < 1024);
	s.boundRadius = (int32_t)sqrt32(half[0] * half[0] + half[1] * half[1] + half[2] * half[2]) + 32;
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

#ifdef GTASADS_PREDICTTEST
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
#ifdef GTASADS_PREDICTTEST
	const u32 before = timing::ticks();
	const u32 spent = timing::usSince(start);
#endif
	const Build result = commitList(s, start, budget);
#ifdef GTASADS_PREDICTTEST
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
	struct CachedPos { int v; s32 p[3]; };
	CachedPos posCache[128];
	for (int& a = job.atom; a < m->numAtomics; ++a) {
		const ds::ModelAtomic& atom = m->atomics[a];
		if (atom.geometry >= m->numGeoms) continue;
		const mdl::Geometry& geo = m->geoms[atom.geometry];
		const s32* frame = compileFrame(*m, atom.frame);
		const bool translate = job.translate;
		for (CachedPos& c : posCache) c.v = -1;
		const int nv = geo.h->numVerts, ue = geo.h->uvExp;
		for (int& mi = job.material; mi < geo.h->numMaterials; ++mi) {
			const ds::GeometryMaterial& mat = geo.mats[mi];
			const TexEntry* te = nullptr;
			if (mat.texture[0]) {
				const uint32_t h = ds::fnv1a(mat.texture);
				for (int k = 0; k < s.numTex && !te; k++)
					if (s.tex[k] != NONE && s_tex[s.tex[k]].state == TEX_READY && s_tex[s.tex[k]].nameHash == h)
						te = &s_tex[s.tex[k]];
			}
			if (job.chunked && dl.words() + 8 > CHUNK_WORDS && !flushChunk(s))
				return failCompile(s, 3, s.listBytes + (CHUNK_WORDS + 1) * sizeof(u32));
			if (!job.index) {
				job.lastCol = 0xFFFFFFFF;
				job.triangles = false;
				const int alpha = mat.alpha >= 248 ? 31 : (mat.alpha >> 3) | 1;
				dl.cmd(gx::CMD_POLYGON_ATTR, POLY_ALPHA(alpha) | POLY_CULL_BACK | POLY_FOG | POLY_FORMAT_LIGHT0);
				dl.cmd(gx::CMD_TEXIMAGE_PARAM, te ? te->param : 0);
				if (te && te->hasPal) dl.cmd(gx::CMD_PLTT_BASE, te->pal);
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
					if (uv) scaleUV(geo.uv[vi[k]], scaleU, scaleV, tu[k], tv[k]);
				}
				// UVs tile a lot (roads): shift each triangle by whole repeats so
				// the 12.4 texcoords stay inside +-2048 texels
				s32 su = 0, sv = 0;
				if (uv) {
					const s32 pu = tw * 16, pv = th * 16;
					s32 mu = tu[0], mv = tv[0];
					for (int k = 1; k < 3; k++) {
						if (tu[k] < mu) mu = tu[k];
						if (tv[k] < mv) mv = tv[k];
					}
					su = mu & -pu;  // power-of-two DS texture sizes, floor even for negative UVs
					sv = mv & -pv;
				}
				int rotation = i + 5 < end ? stripPair(vi, geo.idx + i + 3, nv) : -1;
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
				if (pair || !triangles) dl.cmd(gx::CMD_BEGIN_VTXS, pair ? GL_TRIANGLE_STRIP : GL_TRIANGLES);
				triangles = !pair;
				for (int j = 0; j < (pair ? 4 : 3); j++) {
					const int k = pair && j < 3 ? (rotation + j) % 3 : j;
					const int v = vi[k];
					u32 texcoord = 0;
					if (uv) {
						s32 u = tu[k] - su, t = tv[k] - sv;
						u = u > 32767 ? 32767 : u;
						t = t > 32767 ? 32767 : t;
						texcoord = (u16)u | ((u32)(u16)t << 16);
					}
					const u16 prelit = geo.color ? geo.color[v] : 0x7FFF;
					const u16 c = mul15(prelit, mat.color);
					CachedPos& cp = posCache[(unsigned)v & 127];
					if (cp.v != v) {
						cp.v = v;
						atomicPos(geo, v, frame, translate, cp.p);
					}
					const s32 x = cp.p[0] >> e, y = cp.p[1] >> e, z = cp.p[2] >> e;
					job.previous.emitPrelit(dl, x, y, z, uv, texcoord, c, lastCol);
				}
				if (pair) { i += 3; ++tris; }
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

#if defined(GTASADS_DEBUG) && defined(GTASADS_ASMTEST)
uint32_t slowestCompileUs, slowestModel, compileCount, compileFailures, compileSlices;
#endif

// LOADING -> READY once every texture is uploaded (or failed).
static bool finishLoad(Slot& s, u32 start, u32 budget) {
	if (job.owner && job.owner != &s) return false;
	for (int k = 0; k < s.numTex; k++)
		if (s.tex[k] != NONE && (s_tex[s.tex[k]].state == TEX_QUEUED ||
		                         s_tex[s.tex[k]].state == TEX_STAGED)) return false;
	job.owner = &s;
#ifdef GTASADS_DEBUG
	const u32 compileT0 = timing::ticks();
#endif
	const Build result = job.words ? storeList(s, start, budget) : compile(s, start, budget);
#ifdef GTASADS_DEBUG
	const u32 elapsed = timing::usSince(compileT0);
	s_stats.compileUs += elapsed;
#ifdef GTASADS_ASMTEST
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
	s.state = SLOT_READY;
	return true;
}

// ----------------------------------------------------------------------------
// Sectors (CWorld sector window)
// ----------------------------------------------------------------------------
// Cached candidates contain pointers into the current sector window.
static bool s_viewValid;
#ifdef GTASADS_ASMTEST
uint32_t cacheInvalidations;
#endif
static void invalidateGeometry() {
#ifdef GTASADS_ASMTEST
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
#ifdef GTASADS_SCMIPLTEST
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

// CStreamedScripts object brains. Copy the placement, never retain a sector
// pointer across streaming updates. Use 1/128 m to square the 70 m range
// in 32 bits. Prefer the nearest owner within its own activation radius.
int nearbyMapShop(float x, float y, float z, Instance& out) {
	if (!ready()) return 0;
	const int px=int(x*128), py=int(y*128), pz=int(z*128);
	constexpr int range=70*128;
	int best=range*range, model=0;
	for (const auto& sc : s_sectors) {
		if (!sc.used) continue;
		for (int i=0; i<sc.count; ++i) {
			const auto& in=sc.inst[i];
			const int dx=(in.pos[0]>>5)-px, dy=(in.pos[1]>>5)-py, dz=(in.pos[2]>>5)-pz;
			if (abs(dx)>range || abs(dy)>range || abs(dz)>range) continue;
			const int d=dx*dx+dy*dy+dz*dz;
			if (d>best) continue;
			const int first=d<=6*128*6*128 ? 14 : 21;
			for (int j=first; j<=23; ++j) {
				if (in.model!=s_scriptModels[j] || !collisionEnabled(in)) continue;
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
	for (unsigned i=0;i<s_editCount;++i) {
		const auto& e=s_edits[i];
		if (e.disabled && e.current==in.model && e.matches(in)) return false;
	}
	return true;
}

bool collisionEnabled(const Instance& in) {
	return !replacedGate(in) && placementEnabled(in);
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

static bool loadSector(int sx, int sy) {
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
	if (ws.count) {
		mem::Scratch scratch;
		Inst* source = (Inst*)scratch.alloc(sizeof(Inst) * ws.count);
		if (!source) return false;
		if (fseek(s_file, (long)(s_hdr.instancesOffset + ws.first * sizeof(Inst)), SEEK_SET) ||
		    fread(source, sizeof(Inst), ws.count, s_file) != ws.count) return false;
		auto enabled = [](const Inst& in) {
			return (in.area == s_area || in.area == 13) && (!in.ipl || (s_iplActive & in.ipl));
		};
		for (int i = 0; i < ws.count; i++) {
			if (s_hdr.version == 6) source[i].ipl = 0;
			ipls |= source[i].ipl;
			if (enabled(source[i])) ++count;
		}
		if (count) inst = (Inst*)streamAlloc(sizeof(Inst) * count, mem::TAG_WORLD);
		if (count && !inst) return false;
		int n = 0;
		for (int i = 0; i < ws.count; i++) {
			if (!enabled(source[i])) continue;
			inst[n] = source[i];
			int16_t* r = inst[n].m;
			for (int row = 0; row < 3; row++) {      // SA (x,y,z) -> GL (x,z,-y)
				const int16_t y = r[row * 3 + 1], z = r[row * 3 + 2];
				r[row * 3 + 1] = z;
				r[row * 3 + 2] = (int16_t)-y;
			}
			if (inst[n].model >= s_hdr.numModels) inst[n].model = 0;
			for (unsigned j=0;j<s_editCount;++j) {
				const auto& e=s_edits[j];
				if (inst[n].model==e.original && e.matches(inst[n])) { inst[n].model=e.current; break; }
			}
			n++;
		}
	}
	invalidateGeometry();
	*sc = { (int16_t)sx, (int16_t)sy, count, 1, ipls, inst, { 0, 0, 0 }, 0 };
	// sector sphere for the scan's early-out: centre = sector middle at the
	// mean height, reach = farthest instance surface
	const int size = s_hdr.sectorSize;
	int32_t zs = 0;
	for (int i = 0; i < count; i++) zs += inst[i].pos[2] >> 8;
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
			suspend();
		for (Sector& sc : s_sectors)
			if (sc.used && !inWindow(sc.sx, sc.sy)) freeSector(sc);
		s_centerX = cx;
		s_centerY = cy;
		s_windowR = r;
		s_windowDirty = s_nearDirty = true;
	}
	if (!s_windowDirty) return;
	bool missing = false, nearMissing = false;
	for (int ring = 0; ring <= r; ring++) {
		for (int sy = cy - ring; sy <= cy + ring; sy++) {
			if (sy < 0 || sy >= s_hdr.gridH) continue;
			for (int sx = cx - ring; sx <= cx + ring; sx++) {
				if (sx < 0 || sx >= s_hdr.gridW || !inWindow(sx, sy) ||
				    (iabs(sx - cx) != ring && iabs(sy - cy) != ring)) continue;
				bool have = false;
				for (const Sector& sc : s_sectors)
					if (sc.used && sc.sx == sx && sc.sy == sy) { have = true; break; }
				if (have) continue;
				if (maxLoads > 0 && loadSector(sx, sy)) maxLoads--;
				else {
					missing = true;
					if (ring <= 1) nearMissing = true;
				}
			}
		}
	}
	s_windowDirty = missing;
	s_nearDirty = nearMissing;
	int n = 0, ni = 0;
	for (const Sector& sc : s_sectors)
		if (sc.used) { n++; ni += sc.count; }
	s_stats.sectors = (uint16_t)n;
	s_stats.instances = (uint16_t)ni;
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

// Instances drawn last frame (open addressing on the Inst pointer, rebuilt
// every draw): budget hysteresis per instance, not per model.
static constexpr int DRAWN_HASH = 1024;
static_assert(DRAWN_HASH >= 2 * WORLD_VISIBLE_MAX);
static const Inst* s_drawn[2][DRAWN_HASH];
static int s_drawnCur;
static constexpr int32_t NEW_MARGIN = 192;   // polys a newcomer needs on top of its estimate

static inline uint32_t drawnHash(const Inst* p) { return ((uint32_t)p >> 5) * 2654435761u >> 22; }

// scan() runs before draw() flips the tables: s_drawnCur still holds last frame
static bool wasDrawn(const Inst* p) {
	const Inst* const* t = s_drawn[s_drawnCur];
	for (uint32_t h = drawnHash(p);; h = (h + 1) & (DRAWN_HASH - 1)) {
		if (t[h] == p) return true;
		if (!t[h]) return false;
	}
}

static void markDrawn(const Inst* p) {
	const Inst** t = s_drawn[s_drawnCur];
	uint32_t h = drawnHash(p);
	while (t[h] && t[h] != p) h = (h + 1) & (DRAWN_HASH - 1);
	t[h] = p;
}

// HD instances with a LOD drawn this frame, keyed by (model, position): a LOD
// asks whether its own HD drew in O(1). (The old linear search over every
// visible instance for each LOD cost ~2-3 ms per frame with ~200 candidates.)
struct HdDrawn { int32_t pos[3]; uint16_t model, gen; };
static constexpr int HD_DRAWN = 512;
static HdDrawn s_hdDrawn[HD_DRAWN];
static uint16_t s_hdGen = 1;

static inline uint32_t hdHash(uint16_t model, const int32_t* p) {
	return ((uint32_t)p[0] * 73856093u ^ (uint32_t)p[1] * 19349663u ^ (uint32_t)p[2] * 83492791u ^
	        model * 2654435761u) >> 23;
}

static void markHdDrawn(const Inst& in) {
	uint32_t h = hdHash(in.model, in.pos);
	for (int n = 0; n < HD_DRAWN; n++, h = (h + 1) & (HD_DRAWN - 1)) {
		HdDrawn& e = s_hdDrawn[h];
		if (e.gen == s_hdGen && (e.model != in.model || memcmp(e.pos, in.pos, sizeof e.pos))) continue;
		e.gen = s_hdGen;
		e.model = in.model;
		memcpy(e.pos, in.pos, sizeof e.pos);
		return;
	}
}

static bool hdDrawnFor(const Inst& lod) {
	uint32_t h = hdHash(lod.linkedModel, lod.pos);
	for (int n = 0; n < HD_DRAWN; n++, h = (h + 1) & (HD_DRAWN - 1)) {
		const HdDrawn& e = s_hdDrawn[h];
		if (e.gen != s_hdGen) return false;
		if (e.model == lod.linkedModel && !memcmp(e.pos, lod.pos, sizeof e.pos)) return true;
	}
	return false;
}

static void addWant(uint16_t model, int32_t key) {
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
}

// Sector and instance range checks bound each delta to +/-0x6000.
// The tighter model sphere can shift beyond that range, so use full
// products there. Keep one Q12 shift after the complete dot product.
template<bool packed>
static inline int32_t project(const int16_t* axis, int32_t dx, int32_t dy, int32_t dz) {
#if defined(ARM9)
	if constexpr (packed) {
		uint32_t xy;
		memcpy(&xy, axis, sizeof xy);
		int32_t sum;
		asm("smulbb %0, %1, %2\n\t"
		    "smlabt %0, %3, %2, %0\n\t"
		    "smlabb %0, %4, %5, %0"
		    : "=&r"(sum) : "r"(dx), "r"(xy), "r"(dy), "r"(dz), "r"(axis[2]));
		return sum >> 12;
	}
#endif
	return (dx * axis[0] + dy * axis[1] + dz * axis[2]) >> 12;
}

// Sphere vs the view frustum, camera-relative 1/16 m. tan(hfov) 0.7698 /
// 0.5774 and sec 1.262 / 1.155 for the 60 deg 4:3 projection (4.12).
template<bool packed>
static inline bool inFrustum(const Cam& c, int32_t dx, int32_t dy, int32_t dz, int32_t rad) {
	const int32_t z = project<packed>(c.f, dx, dy, dz);
	if (z <= -rad) return false;
	const int32_t x = project<packed>(c.r, dx, dy, dz);
	if (iabs(x) > ((z * c.tanX) >> 12) + ((rad * c.secX) >> 12)) return false;
	const int32_t y = project<packed>(c.u, dx, dy, dz);
	return iabs(y) <= ((z * c.tanY) >> 12) + ((rad * c.secY) >> 12);
}

#if defined(GTASADS_ASMTEST)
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

static bool sameView(const Cam& c, uint8_t hidden) {
	if (!s_viewValid || !c.frustum || c.view != s_cacheCam.view ||
	    c.tanX != s_cacheCam.tanX || c.tanY != s_cacheCam.tanY || c.hour != s_cacheCam.hour || hidden != s_cacheFilter) return false;
	for (int k = 0; k < 3; ++k)
		if (c.eye[k] != s_cacheCam.eye[k] || c.f[k] != s_cacheCam.f[k] ||
		    c.r[k] != s_cacheCam.r[k] || c.u[k] != s_cacheCam.u[k]) return false;
	return true;
}

// Linked model readiness can change during streaming even with a fixed camera.
static __attribute__((noinline)) bool skipDistantHd(const Inst& in) {
	const uint16_t linked = s_slotOf[in.linkedModel];
	if (linked != NONE && s_slots[linked].state == SLOT_READY) return true;
	if (legacyLod) return linked == NONE;
	// Keep resident HD until its fallback arrives. Only start a distant
	// HD load when the linked LOD failed.
	const uint16_t hd = s_slotOf[in.model];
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
	for (int sector = first; sector < WORLD_SECTOR_SLOTS; sector += stride) {
		const Sector& sc = s_sectors[sector];
		if (!sc.used || !sc.count) continue;
		{   // whole sector out of range / behind the camera (and not close)
			const int32_t dx = sc.c[0] - c.eye[0], dy = sc.c[1] - c.eye[1], dz = sc.c[2] - c.eye[2];
			if (iabs(dx) > 0x4000 || iabs(dy) > 0x4000 || iabs(dz) > 0x4000) continue;
			const int32_t d2 = col::internal::distanceSquared(dx, dy, dz);
			const int64_t range = c.view + sc.reach, close = 40 * 16 + sc.reach;
			if (d2 > range * range) continue;
			if (c.frustum && d2 > close * close && !inFrustum<true>(c, dx, dy, dz, sc.reach)) continue;
		}
		for (int i = 0; i < sc.count; i++) {
			const Inst& in = sc.inst[i];
			if (replacedGate(in)) continue;
			if constexpr (stride > 1)
				if (s_slotOf[in.model] != NONE) continue;
			const ModelLite& ml = s_models[in.model];
			const uint8_t skip = ml.detail & hidden;
			if (skip) {
				counts.wires += (skip & DETAIL_WIRES) != 0;
				counts.clutter += (skip & DETAIL_CLUTTER) != 0;
				counts.poles += (skip & DETAIL_POLES) != 0;
				continue;
			}
			if (ml.on != ml.off) {
				const bool vis = ml.on < ml.off ? c.hour >= ml.on && c.hour < ml.off : c.hour >= ml.on || c.hour < ml.off;
				if (!vis) continue;
			}
			const int32_t dx = (in.pos[0] >> 8) - c.eye[0], dy = (in.pos[1] >> 8) - c.eye[1],
			              dz = (in.pos[2] >> 8) - c.eye[2];
			const int32_t rad = ml.radius * 16;
			const int32_t reach = c.view + rad;
			if (iabs(dx) > reach || iabs(dy) > reach || iabs(dz) > reach || reach > 0x6000) continue;   // d^2 fits s32
			const int32_t d2 = col::internal::distanceSquared(dx, dy, dz);
			if (d2 > reach * reach) continue;
			const int32_t sw = (in.lodSwitch & 0x7FFF) * 16;
			if constexpr (direct) {
				if (skipLinked(in, d2, sw)) continue;
			}
			int32_t dd = ml.drawDist * 16 + rad;
			if (!(in.lodSwitch & 0x8000) && sw && in.linkedModel < s_hdr.numModels &&
			    dd < sw + rad) dd = sw + rad;
			if (dd > 0x6000) dd = 0x6000;
			if (d2 > dd * dd) continue;
			const bool inside = !c.frustum || inFrustum<true>(c, dx, dy, dz, rad);
			visit(in, d2, inside);
		}
	}
	return counts;
}

#ifdef GTASADS_ASMTEST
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
	const uint16_t hd = s_slotOf[in.linkedModel];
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
#ifdef GTASADS_ASMTEST
	s_stats.missing = s_stats.missingNear = 0;
#endif
#ifdef GTASADS_PREDICTTEST
	probeCount = 0;
#endif
	uint16_t candidates = 0, culled = 0;
	auto visit = [&](const Inst& in, int32_t d2, bool inView, const Prop* prop=nullptr) __attribute__((always_inline)) {
		const int32_t rad = s_models[in.model].radius * 16;
		const int32_t sw = (in.lodSwitch & 0x7FFF) * 16;
		if constexpr (cached) {
			if (skipLinked(in, d2, sw)) return;
		}
		candidates++;
		const uint16_t si = s_slotOf[in.model];
		// Match LODs through the HD name, including abbreviated LOD names.
		const uint16_t base = (in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels ?
		                      in.linkedModel : in.model;
#ifdef GTASADS_PREDICTTEST
		if (inView && c.frustum && (in.lodSwitch & 0x8000) && in.linkedModel < s_hdr.numModels) {
			if (probeCount < WORLD_VISIBLE_MAX) lodProbe[probeCount++] = &in;
			else ++lodOverflow;
		}
#endif
		int32_t visRad = rad;
		int64_t visD2 = d2;
		if (inView && c.frustum && si != NONE && s_slots[si].state == SLOT_READY &&
		    rad > s_slots[si].boundRadius + 8 * 16) {
			const Slot& s = s_slots[si];
			const int32_t dx = (in.pos[0] >> 8) - c.eye[0], dy = (in.pos[1] >> 8) - c.eye[1],
			              dz = (in.pos[2] >> 8) - c.eye[2];
			int64_t px = 0, py = 0, pz = 0;
			for (int k = 0; k < 3; k++) {
				px += (int64_t)s.boundCenter[k] * in.m[k * 3];
				py -= (int64_t)s.boundCenter[k] * in.m[k * 3 + 2];
				pz += (int64_t)s.boundCenter[k] * in.m[k * 3 + 1];
			}
			const int32_t visDx = dx + (int32_t)(px >> 20);
			const int32_t visDy = dy + (int32_t)(py >> 20);
			const int32_t visDz = dz + (int32_t)(pz >> 20);
			visRad = s.boundRadius;
			inView = inFrustum<false>(c, visDx, visDy, visDz, visRad);
			if (inView) visD2 = (int64_t)visDx * visDx + (int64_t)visDy * visDy + (int64_t)visDz * visDz;
		}
		if (!inView) {
			if (si == NONE) return;
			// Keep the normal turn-around margin except behind a moving car.
			if (d2 < (40 * 16 + rad) * (40 * 16 + rad)) {
				if (!(leadDx | leadDy) || d2 < (24 * 16 + rad) * (24 * 16 + rad) ||
				    ((in.pos[0] >> 8) - c.eye[0]) * leadDx + ((in.pos[1] >> 8) - c.eye[1]) * leadDy >= 0)
					s_slots[si].lastUse = s_frame;
			}
			culled++;
			return;
		}
		const int32_t d = visD2 > INT_MAX ? c.view + visRad : (int32_t)sqrt32((uint32_t)visD2);
		const int32_t near = d - visRad > 0 ? d - visRad : 0;
#ifdef GTASADS_ASMTEST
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
				const int x = (in.pos[0] >> 8) - c.eye[0];
				const int y = (in.pos[1] >> 8) - c.eye[1];
				const int future = d2 + leadDx * leadDx + leadDy * leadDy - 2 * (x * leadDx + y * leadDy);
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
		if (s.state == SLOT_FAILED && s.readSize) {
			// Revisit nearby road failures before the car passes them. The
			// GX list may fit across multiple blocks once memory is released.
			const bool road = (leadDx || leadDy) && near < 64 * 16 && (s_models[base].detail & SURFACE);
			if (s_frame - s.lastUse < (road ? 16u : 120u)) return;
			const auto heap = mem::stats(mem::REGION_STREAM);
			if (s.readDone <= heap.largestFree || (road && s.readDone <= heap.capacity - heap.used && heap.largestFree >= 1024)) {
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
		const uint8_t tier = ground ? 4 : near < (was ? 40 : 32) * 16 ? 3 :
		                     near < (was ? 88 : 80) * 16 ? 2 :
		                     near < (was ? 128 : 120) * 16 ? 1 : 0;
		const int32_t apparent = visRad >= near + 64 ? 1023 : div32(visRad << 10, near + 64);
		const int32_t distance = near < c.view ? c.view - near : 0;
		const int32_t distClamped = distance < 8000 ? distance : 8000;
		const int32_t key = (int32_t)tier * 32768 + (exitFloor ? 4096 : 0) + (was ? 1024 : 0) +
		                    ((in.lodSwitch & 0x8000) ? 0 : 256) +
		                    distClamped * 3 + apparent;
		const uint8_t inside = near == 0 ? 1 : 0;
		// Script props retain their normal visibility priority until the final sort.
		const int8_t drawTier=prop && prop->drawLast ? -1 : tier;
		const Vis item={ &in, si, was, inside, drawTier, prop && prop->scorched, key };
		if (s_numVis < WORLD_VISIBLE_MAX) {
			s_vis[s_numVis++] = item;
		} else {
			int smallest = 0;
			for (int j = 1; j < s_numVis; j++)
				if (s_vis[j].key < s_vis[smallest].key) smallest = j;
			if (key > s_vis[smallest].key) s_vis[smallest] = item;
		}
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

static void scan(const Cam& c) {
	const uint8_t hidden = detailFilter();
	const bool repeat = sameView(c, hidden);
#ifdef GTASADS_ASMTEST
	const bool hit = repeat && s_cached >= 0 && s_cached <= WORLD_VISIBLE_MAX;
#endif
	if (!repeat) {
		s_viewValid = c.frustum;
		s_cacheCam = c;
		s_cacheFilter = hidden;
		s_cached = -1;
	} else if (s_cached < 0) {
		buildCache(c, hidden);
	}
#ifdef GTASADS_ASMTEST
	if (hit) {
		++cacheHits;
#ifdef GTASADS_CACHECHECK
		checkCache(c, hidden);
#endif
	} else ++cacheMisses;
#endif
	if (s_cached >= 0 && s_cached <= WORLD_VISIBLE_MAX) scanPass<true>(c, hidden);
	else scanMoving(c, hidden);
}

#ifdef GTASADS_ASMTEST
// After the last timing window, exercise key changes without moving the player.
void cacheTest(FILE* out) {
	const Cam base = s_cacheCam;
	const uint8_t filter = s_cacheFilter;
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
	fprintf(out, "view errors=%u/18 candidates=%d checks=%lu mismatches=%lu\n",
	        errors, s_cached, cacheChecks, cacheErrors);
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
	c.f[0] = (int16_t)(-(cp * sy) >> 12); c.f[1] = (int16_t)((cp * cy) >> 12); c.f[2] = (int16_t)-sp;
	c.r[0] = (int16_t)cy;                 c.r[1] = (int16_t)sy;                c.r[2] = 0;
	c.u[0] = (int16_t)(-(sp * sy) >> 12); c.u[1] = (int16_t)((sp * cy) >> 12); c.u[2] = (int16_t)cp;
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
		if (!ahead.source.pack().read(ahead.source.offset + ahead.bytes, ahead.data + ahead.bytes, bytes)) {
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
	scanGeometry<true, 4>(future, s_lastDetailFilter, [&](const Inst& in, int32_t d2, bool inside) {
		if (!inside) return;
		const int32_t x = (in.pos[0] >> 8) - future.eye[0];
		const int32_t y = (in.pos[1] >> 8) - future.eye[1];
		if (x * dx + y * dy <= 0) return;
		for (int i = 0; i < s_numWant; ++i)
			if (s_want[i].model == in.model) return;
		// At speed, favour candidates along the projected travel corridor.
		int near = (int)sqrt32(d2) - s_models[in.model].radius * 16;
		if (dx * dx + dy * dy > (12 * 16) * (12 * 16))
			near += std::min<int>(24 * 16, iabs(x * dy - y * dx) >> 10);
		if (near < best) { model = in.model; best = near; }
	}, slice++ & 3);
	if (model == NONE || timing::usSince(start) + 500 >= budget) return;
	ModelSource src{};
	if (!findSource(model, src) || !src.size || src.size > 24 * 1024) return;
	auto* data = (uint8_t*)mem::reserveScratchTail(src.size);
	if (!data) return;
	ahead = {src, data, s_frame, 0, dx, dy, model};
#ifdef GTASADS_ASMTEST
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
		int parse = -1;
		for (int i = 0; i < WORLD_MODEL_SLOTS; i++)
			if (s_slots[i].state == SLOT_READING && s_slots[i].readDone == s_slots[i].readSize &&
			    (parse < 0 || s_slots[i].priority < s_slots[parse].priority)) parse = i;
		if (parse < 0) break;
#ifdef GTASADS_DEBUG
		const u32 parseT0 = timing::ticks();
#endif
		finishRead(s_slots[parse]);
#ifdef GTASADS_DEBUG
		s_stats.modelParseUs += timing::usSince(parseT0);
#endif
		worked = true;
	}
	for (int reads = 0; reads < 2 && timing::usSince(t0) < budgetUs; reads++) {
		int best = -1;
		for (int i = 0; i < WORLD_MODEL_SLOTS; i++)
			if (s_slots[i].state == SLOT_READING && s_slots[i].readDone < s_slots[i].readSize &&
			    (best < 0 || s_slots[i].priority < s_slots[best].priority)) best = i;
		if (best < 0) break;
		Slot& s = s_slots[best];
		const u32 left = s.readSize - s.readDone;
		const u32 bytes = left < MODEL_READ_BYTES ? left : MODEL_READ_BYTES;
		Pack& pack = s.interior ? streaming::g_interiors : streaming::g_models;
#ifdef GTASADS_DEBUG
		const u32 readT0 = timing::ticks();
#endif
		const bool readOk = pack.read(s.readOffset + s.readDone, (uint8_t*)s.blob + s.readDone, bytes);
#ifdef GTASADS_DEBUG
		s_stats.modelReadUs += timing::usSince(readT0);
		s_stats.modelSeekUs += pack.lastSeekUs();
		s_stats.modelDataUs += pack.lastDataUs();
#endif
		if (!readOk) {
			releaseSource(s);
			s.state = SLOT_FAILED;
			continue;
		}
		s.readDone += bytes;
		worked = true;
		if (s.readDone == s.readSize && timing::usSince(t0) < budgetUs) {
#ifdef GTASADS_DEBUG
			const u32 parseT0 = timing::ticks();
#endif
			finishRead(s);
#ifdef GTASADS_DEBUG
			s_stats.modelParseUs += timing::usSince(parseT0);
#endif
		}
	}
	for (int reads = 0; reads < 2 && timing::usSince(t0) < budgetUs; reads++) {
		if (s_stageBytes >= STAGE_BYTES) break;
		int best = -1, priority = 0x7FFFFFFF;
		for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
			const Slot& s = s_slots[i];
			if (s.state != SLOT_LOADING) continue;
			for (int k = 0; k < s.numTex; k++)
				if (s.tex[k] != NONE && s_tex[s.tex[k]].state == TEX_QUEUED && s.priority < priority) {
					priority = s.priority;
					best = s.tex[k];
				}
		}
		if (best < 0) break;
		TexEntry& t = s_tex[best];
		if (s_stageBytes && t.size > STAGE_BYTES - s_stageBytes) break;
#ifdef GTASADS_DEBUG
		const u32 readT0 = timing::ticks();
#endif
		void* buf = streamAlloc(t.size, mem::TAG_TEXTURE);
		if (!buf) break;
		Pack& pack = s_txds[t.txd].pad ? streaming::g_interiors : streaming::g_models;
		const bool readOk = pack.read(t.offset, buf, t.size);
#ifdef GTASADS_DEBUG
		s_stats.texReadUs += timing::usSince(readT0);
		s_stats.texSeekUs += pack.lastSeekUs();
		s_stats.texDataUs += pack.lastDataUs();
#endif
		if (readOk &&
		    t.size >= sizeof(ds::TexHeader) && ((const ds::TexHeader*)buf)->magic == DS_FOURCC('D', 'T', 'E', 'X')) {
			t.staging = buf;
			t.state = TEX_STAGED;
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
		if (s_slots[i].state == SLOT_LOADING && timing::usSince(t0) < budgetUs) worked |= finishLoad(s_slots[i], t0, budgetUs);
		pendingLoads += s_slots[i].state == SLOT_LOADING || s_slots[i].state == SLOT_READING;
	}
	for (int i = 0; i < s_numWant && maxStarts > 0 && pendingLoads < (s_area == 14 ? 1 : MAX_LOADING) && timing::usSince(t0) < budgetUs; i++) {
		if (s_slotOf[s_want[i].model] != NONE) continue;
#ifdef GTASADS_DEBUG
		const u32 startT0 = timing::ticks();
#endif
		const bool started = startLoad(s_want[i].model, s_want[i].key);
#ifdef GTASADS_DEBUG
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
	uint16_t ready = 0, loading = 0, texN = 0, texF = 0;
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
		ready += s_slots[i].state == SLOT_READY;
		loading += s_slots[i].state == SLOT_LOADING || s_slots[i].state == SLOT_READING;
	}
	for (int i = 0; i < WORLD_TEX_ENTRIES; i++) {
		texN += s_tex[i].state == TEX_READY;
		texF += s_tex[i].state == TEX_FAILED;
	}
	s_stats.modelsReady = ready;
	s_stats.modelsLoading = loading;
	s_stats.textures = texN;
	s_stats.texFailed = texF;
	s_stats.listBytes = s_listBytes;
	s_stats.texVram = s_texVram;
}

void update(float x, float y, float leadX, float leadY) {
	if (!ready()) return;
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
#ifdef GTASADS_DEBUG
#ifdef GTASADS_ASMTEST
	slowestCompileUs = compileCount = compileFailures = compileSlices = 0;
	slowestModel = NONE;
#endif
	s_stats.sectorUs = s_stats.modelReadUs = s_stats.modelSeekUs = s_stats.modelDataUs =
		s_stats.modelParseUs = s_stats.texReadUs = s_stats.texSeekUs = s_stats.texDataUs =
		s_stats.compileUs = s_stats.startUs = 0;
	const u32 sectorT0 = timing::ticks();
#endif
	updateSectors(x, y, s_boost ? 4 : 2);
#ifdef GTASADS_DEBUG
	s_stats.sectorUs = timing::usSince(sectorT0);
#endif
	// Driving allows one new model per update to bound heap pressure.
	const bool fastDrive = player::driving();
	// Bias the existing queue without moving the collision window away from CJ.
	const bool scripted = sceneHint.frames > 0;
	if (scripted) {
		--sceneHint.frames;
		leadX = fmaxf(-48.f, fminf(48.f, sceneHint.x - x));
		leadY = fmaxf(-48.f, fminf(48.f, sceneHint.y - y));
	}
	leadDx = (int)(leadX * 16);
	leadDy = (int)(leadY * 16);
	if (leadDx * leadDx + leadDy * leadDy < 16 * 16 || s_area || (!fastDrive && !scripted)) leadDx = leadDy = 0;
#ifdef GTASADS_PREDICTTEST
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
}

// After the HUD, only resume an existing GX job. Never issue a file
// read here. Leave time for the final allocation/copy and glFlush.
#ifdef GTASADS_ASMTEST
uint32_t extraUs, extraDone, extraFailed;
#endif
void finishFrame() {
#ifdef GTASADS_ASMTEST
	extraUs = extraDone = extraFailed = 0;
#endif
	if (!job.owner) return;
	const int line = REG_VCOUNT;
	// DS scanlines take ~63.5 us. Avoid VBlank itself and the last 48 lines.
	if (line >= 136) return;
	const u32 budget = std::min<u32>((144 - line) * 63, UPDATE_US);
	const u32 start = timing::ticks();
#ifdef GTASADS_ASMTEST
	const u32 done = compileCount, failed = compileFailures;
#endif
	finishLoad(*job.owner, start, budget);
	const u32 elapsed = timing::usSince(start);
	s_stats.updateUs += elapsed;
#ifdef GTASADS_ASMTEST
	extraUs = elapsed;
	extraDone = compileCount - done;
	extraFailed = compileFailures - failed;
#endif
}

int area() { return s_area; }
static void resetArea(int area) {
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
			const int slot = s_slotOf[in.model];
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
				const s32* center = s_slots[slot].boundCenter;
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
		const uint16_t slot = s_slotOf[n.model];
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
			const int slot = s_slotOf[in.model];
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
	s_models = (ModelLite*)mem::alloc(sizeof(ModelLite) * s_hdr.numModels, mem::TAG_WORLD);
	s_txds = (ds::WorldTxd*)mem::alloc(sizeof(ds::WorldTxd) * (s_hdr.numTxds ? s_hdr.numTxds : 1), mem::TAG_WORLD);
	s_slotOf = (uint16_t*)mem::alloc(2 * s_hdr.numModels, mem::TAG_WORLD);
	s_slots = (Slot*)mem::zalloc(sizeof(Slot) * WORLD_MODEL_SLOTS, mem::TAG_WORLD);
	s_tex = (TexEntry*)mem::zalloc(sizeof(TexEntry) * WORLD_TEX_ENTRIES, mem::TAG_WORLD);
	s_vis = (Vis*)mem::alloc(sizeof(Vis) * WORLD_VISIBLE_MAX, mem::TAG_WORLD);
	if (!s_models || !s_txds || !s_slotOf || !s_slots || !s_tex || !s_vis) return false;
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
				s_models[i + k] = { wm[k].drawDist, wm[k].radius, wm[k].timeOn, wm[k].timeOff,
				                    0, detailKind(name) };
			}
		}
	}
	if (s_hdr.numTxds && fread(s_txds, sizeof(ds::WorldTxd), s_hdr.numTxds, s_file) != s_hdr.numTxds) return false;
	memset(s_slotOf, 0xFF, 2 * s_hdr.numModels);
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

bool releaseRam(uint32_t bytes, bool critical) {
	critical = critical || cutscene::active();
	if (!ready()) return false;
	bool freed = false;
	while ((critical || s_readEvictions < MAX_READ_EVICTIONS) && mem::stats(mem::REGION_STREAM).largestFree < bytes) {
		int slot = lruSlot();   // prefer undrawn slots first
		if (slot < 0) {
			// Only essential allocations may displace the visible set.
			if (!critical) break;
			bool fits = false;
			int32_t farthest = INT_MIN;
			for (int i = 0; i < WORLD_MODEL_SLOTS; i++) {
				const Slot& s = s_slots[i];
				if (s.state != SLOT_READY) continue;
				const int priority = s.priority - ((s_models[s.model].detail & (SURFACE | FRONT | TERMINAL)) ? 48 * 16 : 0);
				if (fits && priority <= farthest) continue;
				const bool enough = fitsAfterRelease(s, bytes);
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
	}
	return freed;
}

void suspend() {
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
	for (int i = 0; i < WORLD_MODEL_SLOTS; i++)
		if (s_slots[i].state != SLOT_FREE) freeSlot(s_slots[i]);
	for (int i = 0; i < WORLD_TEX_ENTRIES; i++)
		if (s_tex[i].state != TEX_FREE) freeTex(s_tex[i]);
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
#ifdef GTASADS_PREDICTTEST
uint32_t patchFrames;
#endif
static int drawGround(int32_t ox, int32_t oy, int32_t oz, int budget) {
	const int cap = std::min(budget, 80);
	int faces = 0;
	for (int i = 0; i < s_numGround && faces < cap; ++i) {
		const Inst& in = *s_ground[i];
		const uint16_t lod = in.linkedModel < s_hdr.numModels ? s_slotOf[in.linkedModel] : NONE;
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
		col::internal::forFaces(m, col::internal::view(m), lo, hi, [&](const col::Face& f, const int16_t* const tri[3]) {
			if (faces >= cap) return;
			const int nz = f.n[0] * in.m[1] + f.n[1] * in.m[4] + f.n[2] * in.m[7];
			if (nz < col::internal::WALL_NZ * 4096) return;
			if (!started) {
				if (!faces) {
					u8 r, g, b;
					timecycle::worldLight(r, g, b);
					glBindTexture(GL_TEXTURE_2D, 0);
					glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK | POLY_FOG);
					glColor(RGB15(r >> 4, g >> 4, b >> 4));
				}
				MATRIX_RESTORE = VIEW_SLOT;
				for (int k = 0; k < 9; ++k) MATRIX_MULT4x3 = (s32)in.m[k] * 32;
				MATRIX_MULT4x3 = in.pos[0] - ox;
				MATRIX_MULT4x3 = in.pos[2] - oz;
				MATRIX_MULT4x3 = oy - in.pos[1];
				glBegin(GL_TRIANGLES);
				started = true;
			}
			for (int k = 0; k < 3; ++k) glVertex3v16(tri[k][0], tri[k][1], tri[k][2]);
			++faces;
		});
		if (started) glEnd();
	}
#ifdef GTASADS_PREDICTTEST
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

	// Foreground first; apparent size only breaks ties within a distance band.
	std::sort(s_vis, s_vis + s_numVis, [](const Vis& a, const Vis& b) {
		return a.tier!=b.tier ? a.tier>b.tier : a.key>b.key;
	});
	s_drawnCur ^= 1;
	memset(s_drawn[s_drawnCur], 0, sizeof s_drawn[0]);
	if (++s_hdGen == 0) {   // wrapped: stale entries could match generation 1 again
		memset(s_hdDrawn, 0, sizeof s_hdDrawn);
		s_hdGen = 1;
	}

	const int32_t ox = (int32_t)(v.originX * 4096.0f), oy = (int32_t)(v.originY * 4096.0f),
	              oz = (int32_t)(v.originZ * 4096.0f);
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
	int tierStart = 0;
	for (int tier = 4; tier >= -1 && tierStart < s_numVis; tier--) {
		int tierEnd = tierStart;
		while (tierEnd < s_numVis && s_vis[tierEnd].tier >= tier) tierEnd++;
		if (tierEnd == tierStart) continue;
		for (int pass = 0; pass < 2; pass++)
		for (int i = tierStart; i < tierEnd; i++) {
			const Vis& vi = s_vis[i];
			const Inst& in = *vi.inst;
			const bool lod = (in.lodSwitch & 0x8000) != 0;
			if (lod != (pass == 1)) continue;
			if (lod && in.linkedModel != NONE && hdDrawnFor(in)) continue;
			Slot& s = s_slots[vi.slot];
			const uint16_t hd = lod && in.linkedModel < s_hdr.numModels ? s_slotOf[in.linkedModel] : NONE;
			const bool fallback = hd != NONE && s_slots[hd].state == SLOT_READY;
			// Small linked LODs can fill remaining space without displacing
			// the foreground. Keep the full-triangle hardware limit below.
			const bool cheapLod = !legacyLod && lod && in.linkedModel < s_hdr.numModels && s.tris <= 96;
			const int margin = vi.wasDrawn ? 0 : cheapLod ? 48 : fallback ? 96 : NEW_MARGIN;
			// backface culling removes roughly half of a closed model; a model that
			// was not on screen last frame only comes in with room to spare, so the
			// set at the edge of the budget does not flip every frame
			const int limit = vi.inside ? budget - 65 :
			                  std::min(budget - s.tris / 2 - margin, 2048 - 64 - s.tris);
			if (uncounted && polys + uncounted > limit) {
				glGetInt(GL_GET_POLYGON_RAM_COUNT, &polys);
				uncounted = 0;
			}
			if (polys > limit) {
				dropped++;
				if (vi.wasDrawn) s_stats.budgetPops++;
				continue;
			}
			s.lastUse = s_frame;
			const int e = s.scaleExp;
			MATRIX_RESTORE = VIEW_SLOT;
			if (&in == s_door && s_doorAngle != 0.0f) {
				const int32_t cs = cosLerp((int)(s_doorAngle * (32768.0f / 360.0f)));
				const int32_t sn = sinLerp((int)(s_doorAngle * (32768.0f / 360.0f)));
				for (int k = 0; k < 3; k++) {
					const int32_t x = in.m[k * 3], z = in.m[k * 3 + 2];
					MATRIX_MULT4x3 = ((x * cs + z * sn) >> 12) * (1 << e);
					MATRIX_MULT4x3 = (s32)in.m[k * 3 + 1] * (1 << e);
					MATRIX_MULT4x3 = ((z * cs - x * sn) >> 12) * (1 << e);
				}
			} else {
				for (int k = 0; k < 9; k++) MATRIX_MULT4x3 = (s32)in.m[k] * (1 << e);
			}
			MATRIX_MULT4x3 = in.pos[0] - ox;
			MATRIX_MULT4x3 = in.pos[2] - oz;
			MATRIX_MULT4x3 = oy - in.pos[1];
			// Change only light 0 colour, never mutate a shared display list.
			if (vi.scorched) GFX_LIGHT_COLOR=RGB15(6,5,4);
			sendList(s);
			if (vi.scorched) GFX_LIGHT_COLOR=v.worldLight;
			markDrawn(vi.inst);
			if (!lod && in.linkedModel != NONE) markHdDrawn(in);
			drawn++;
			uncounted += s.tris;
		}
		tierStart = tierEnd;
	}
	if (uncounted) glGetInt(GL_GET_POLYGON_RAM_COUNT, &polys);
	MATRIX_RESTORE = VIEW_SLOT;
	// the lists wrote the texture registers behind libnds' back: leave both in
	// the "no texture" state glBindTexture expects
	GFX_TEX_FORMAT = 0;
	GFX_PAL_FORMAT = 0;
	glBindTexture(0, 0);
#ifdef GTASADS_PREDICTTEST
	for (int i = 0; i < probeCount; ++i) {
		const Inst& in = *lodProbe[i];
		const auto ready = [](uint16_t model) {
			const uint16_t slot = s_slotOf[model];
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
