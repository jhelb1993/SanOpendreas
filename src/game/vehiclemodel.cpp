#ifdef ARM9
#include "backend/collision_math.h"
#endif
#include "game/vehiclemodel.h"
#include "game/tuning.h"
#include "game/vehicle.h"
#include "game/scm_traffic.h"
#include "game/player.h"

#include <math.h>
#include <nds.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "backend/skin_build.h"
#include "backend/texture_cache.h"
#include "backend/lighting.h"
#include "assets/model.h"
#include "assets/texture.h"
#include "game/streaming.h"
#include "game/vehicledata.h"
#include "game/world.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/timing.h"
#include "platform/video.h"
#include "render/gxcache.h"

namespace vehmdl {

static constexpr int MAX_TEX = 64;
static constexpr u32 UPLOAD_BYTES = 16 * 1024;   // per vblank, after world::vblank's share
static constexpr uint16_t NONE = 0xFFFF;

// CVehicleModelInfo::ms_vehicleColourTable placeholders (material colours the
// game replaces): four body colours and the four light slots
static constexpr u16 COL_PRIMARY = 7 | 31 << 5;                 // 60,255,0
static constexpr u16 COL_SECONDARY = 31 | 21 << 10;             // 255,0,175
static constexpr u16 COL_THIRD = 31 << 5 | 31 << 10;          // 0,255,255
static constexpr u16 COL_FOURTH = 31 | 31 << 10;              // 255,0,255
static constexpr u16 COL_LIGHT_FL = 31 | 21 << 5;               // 255,175,0
static constexpr u16 COL_LIGHT_FR = 31 << 5 | 25 << 10;         // 0,255,200
static constexpr u16 COL_LIGHT_RL = 23 | 31 << 5;               // 185,255,0
static constexpr u16 COL_LIGHT_RR = 31 | 7 << 5;                // 255,60,0

enum : uint8_t { TEX_FREE, TEX_STAGED, TEX_READY, TEX_FAILED };
struct TexEntry {
	uint32_t txdHash, nameHash;
	uint16_t refs;
	uint8_t state, hasPal;
	// STAGED owns the temporary DTEX. READY owns the uploaded texture.
	union { void* staging; tex::Texture* t; };
	u32 param, pal;
};
static_assert(sizeof(TexEntry) == 24 && offsetof(TexEntry, nameHash) == 4 && offsetof(TexEntry, state) == 10);

struct Dir { FILE* file; const Pack* pack; uint32_t base; int count; ds::TxdEntry* e; };

static Model s_models[MAX_MODELS];
static TexEntry s_tex[MAX_TEX];
static Dir s_generic;
static bool s_genericTried;
static uint32_t s_frame;
static Stats s_stats;
static const uint32_t GENERIC_HASH = ds::fnv1a("vehicle");

const Stats& stats() { return s_stats; }
Model* get(int h) { return (unsigned)h < (unsigned)MAX_MODELS && s_models[h].state != STATE_FREE ? &s_models[h] : nullptr; }
bool ready(int h) { const Model* m = get(h); return m && m->state == STATE_READY; }

// ----------------------------------------------------------------------------
// Textures (model TXD -> models/generic/vehicle.txd parent)
// ----------------------------------------------------------------------------
static void freeTex(TexEntry& t) {
	if (t.state == TEX_READY) tex::unload(t.t);
	else if (t.state == TEX_STAGED) mem::free(t.staging);
	t = {};
}

static void releaseTex(uint16_t i) {
	if (i == NONE || i >= MAX_TEX) return;
	TexEntry& t = s_tex[i];
	if (t.refs && --t.refs == 0) freeTex(t);
}

static void openGeneric() {
	if (s_genericTried) return;
	s_genericTried = true;
	FILE* f = fopen("game:/models/generic/vehicle.txd", "rb");
	ds::TxdHeader th;
	if (!f || fread(&th, sizeof th, 1, f) != 1 || th.magic != DS_FOURCC('D', 'T', 'X', 'D')) {
		if (f) fclose(f);
		hud::log("\x1b[33mvehicle.txd missing\x1b[39m");
		return;
	}
	ds::TxdEntry* e = (ds::TxdEntry*)mem::alloc(sizeof(ds::TxdEntry) * (th.count ? th.count : 1), mem::TAG_TEXTURE);
	if (!e || fread(e, sizeof(ds::TxdEntry), th.count, f) != th.count) {
		mem::free(e);
		fclose(f);
		return;
	}
	s_generic = { f, nullptr, 0, th.count, e };
}

static void* readEntry(const Dir& d, const ds::TxdEntry& e) {
	void* buf = mem::alloc(e.size, mem::TAG_TEXTURE);
	if (!buf) return nullptr;
	bool ok;
	if (d.file) ok = !fseek(d.file, (long)(d.base + e.offset), SEEK_SET) && fread(buf, 1, e.size, d.file) == e.size;
	else ok = (d.pack ? *d.pack : streaming::g_models).read(d.base + e.offset, buf, e.size);
	if (!ok || ((const ds::TexHeader*)buf)->magic != DS_FOURCC('D', 'T', 'E', 'X')) {
		mem::free(buf);
		return nullptr;
	}
	return buf;
}

static uint16_t requestTex(const Dir& model, uint32_t modelHash, const char* name, uint32_t h) {
	const int match = vehicleTextureIndex(s_tex, MAX_TEX, h, modelHash, GENERIC_HASH);
	if (match >= 0) {
		s_tex[match].refs++;
		return (uint16_t)match;
	}
	const int slot = ~match;
	if (slot >= MAX_TEX) return NONE;
	const Dir* dirs[2] = { &model, &s_generic };
	for (int d = 0; d < 2; d++) {
		const int k = textureDirectoryIndex(dirs[d]->e, dirs[d]->count, name);
		if (k >= 0) {
			void* buf = readEntry(*dirs[d], dirs[d]->e[k]);
			if (!buf) return NONE;
			TexEntry& te = s_tex[slot];
			te = {};
			te.txdHash = d ? GENERIC_HASH : modelHash;
			te.nameHash = h;
			te.refs = 1;
			te.state = TEX_STAGED;
			te.staging = buf;
			return (uint16_t)slot;
		}
	}
	return NONE;
}

void vblank() {
	u32 spent = 0;
	for (int i = 0; i < MAX_TEX && spent < UPLOAD_BYTES; i++) {
		TexEntry& te = s_tex[i];
		if (te.state != TEX_STAGED) continue;
		if (!video::textureUploadWindow()) break;
		const ds::TexHeader* h = (const ds::TexHeader*)te.staging;
		tex::Texture* t = tex::load(h, tex::GROUP_GAME);
		// VRAM full / fragmented: the map gives up its oldest unused textures
		for (int n = 0; !t && n < 16 && world::evictTexture(); n++) t = tex::load(h, tex::GROUP_GAME);
		spent += h->texelBytes + h->numColors * 2u;
		const bool paletted = h->numColors != 0;   // h dies with the staging buffer
		mem::free(te.staging);
		te.staging = nullptr;
		if (!t) {
			te.state = TEX_FAILED;
			continue;
		}
		te.t = t;
		te.state = TEX_READY;
		glBindTexture(0, t->id);
		te.param = glGetTexParameter() | GL_TEXTURE_WRAP_S | GL_TEXTURE_WRAP_T;
		int pal = -1;
		if (paletted) glGetColorTableParameterEXT(0, GL_COLOR_TABLE_FORMAT_EXT, &pal);
		te.hasPal = pal >= 0;
		te.pal = pal < 0 ? 0 : (uint32_t)pal;
	}
	if (spent) glBindTexture(0, 0);
}

// ----------------------------------------------------------------------------
// Frames: model-space matrices (row vectors, rows x / y / z images + pos)
// ----------------------------------------------------------------------------
static void mul(const float* a, const float* b, float* o) {   // o = a * b
	float r[12];
	for (int i = 0; i < 3; i++)
		for (int j = 0; j < 3; j++) r[i * 3 + j] = a[i * 3] * b[j] + a[i * 3 + 1] * b[3 + j] + a[i * 3 + 2] * b[6 + j];
	for (int j = 0; j < 3; j++) r[9 + j] = a[9] * b[j] + a[10] * b[3 + j] + a[11] * b[6 + j] + b[9 + j];
	memcpy(o, r, sizeof r);
}

static void toGx(const float* m, s32* o) {
	for (int k = 0; k < 12; k++) o[k] = (s32)(m[k] * 4096.0f);
}

static void local(const mdl::Frame& f, float* m) {
	for (int k = 0; k < 9; k++) m[k] = (float)f.rot[k] * (1.0f / 4096.0f);
	for (int k = 0; k < 3; k++) m[9 + k] = (float)f.pos[k] * (1.0f / 4096.0f);
}

static bool isIdentity(const float* m) {
	static const float I[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
	for (int k = 0; k < 12; k++)
		if (fabsf(m[k] - I[k]) > 0.0005f) return false;
	return true;
}

struct NameComp { const char* base; Comp comp; };
static const NameComp k_comps[] = {
	{ "door_lf", COMP_DOOR_LF }, { "door_rf", COMP_DOOR_RF }, { "door_lr", COMP_DOOR_LR }, { "door_rr", COMP_DOOR_RR },
	{ "bonnet", COMP_BONNET }, { "boot", COMP_BOOT }, { "bump_front", COMP_BUMP_FRONT }, { "bump_rear", COMP_BUMP_REAR },
	{ "windscreen", COMP_WINDSCREEN }, { "wing_lf", COMP_WING_LF }, { "wing_rf", COMP_WING_RF },
	{ "wing_lr", COMP_WING_LR }, { "wing_rr", COMP_WING_RR },
};

// "door_lf_ok" -> (DOOR_LF, OK), "door_lf_dummy" -> (DOOR_LF, ANY) + dummy
static Comp classify(const char* n, Variant& var, bool& dummy) {
	char b[24];
	int len = 0;
	for (; len < 23 && n[len]; len++) b[len] = (char)(n[len] >= 'A' && n[len] <= 'Z' ? n[len] + 32 : n[len]);
	b[len] = 0;
	var = VAR_ANY;
	dummy = false;
	auto strip = [&](const char* suf) {
		const int sl = (int)strlen(suf);
		if (len > sl && !strcmp(b + len - sl, suf)) { len -= sl; b[len] = 0; return true; }
		return false;
	};
	if (strip("_ok")) var = VAR_OK;
	else if (strip("_dam")) var = VAR_DAM;
	else if (strip("_dummy")) dummy = true;
	if (!strcmp(b, "chassis")) return COMP_CHASSIS;
	if (!strcmp(b, "wheel")) return COMP_WHEEL;
	for (const NameComp& c : k_comps)
		if (!strcmp(b, c.base)) return c.comp;
	return COMP_NONE;
}

// CBike::SetupModelNodes / CHeli / CPlane / CBoat frame names that animate
struct NameAnim { const char* name; Anim anim; Vis vis; };
static const NameAnim k_anims[] = {
	{ "forks_front", ANIM_STEER, VIS_ALWAYS }, { "handlebars", ANIM_STEER, VIS_ALWAYS },
	{ "wheel_front", ANIM_WHEEL_F, VIS_ALWAYS }, { "wheel_rear", ANIM_WHEEL_R, VIS_ALWAYS },
	{ "moving_rotor", ANIM_ROTOR, VIS_FAST }, { "static_rotor", ANIM_ROTOR, VIS_SLOW },
	{ "moving_rotor2", ANIM_ROTOR2, VIS_FAST }, { "static_rotor2", ANIM_ROTOR2, VIS_SLOW },
	{ "moving_prop", ANIM_PROP, VIS_FAST }, { "static_prop", ANIM_PROP, VIS_SLOW },
	{ "moving_prop2", ANIM_PROP, VIS_FAST }, { "static_prop2", ANIM_PROP, VIS_SLOW },
	{ "rudder", ANIM_RUDDER, VIS_ALWAYS }, { "elevator", ANIM_ELEVATOR, VIS_ALWAYS },
	{ "elevator_l", ANIM_ELEVATOR, VIS_ALWAYS }, { "elevator_r", ANIM_ELEVATOR, VIS_ALWAYS },
	{ "aileron_l", ANIM_AILERON_L, VIS_ALWAYS }, { "aileron_r", ANIM_AILERON_R, VIS_ALWAYS },
};

static Anim animOf(const char* n, Vis& vis) {
	vis = VIS_ALWAYS;
	for (const NameAnim& a : k_anims)
		if (!strncasecmp(n, a.name, 24)) { vis = a.vis; return a.anim; }
	return ANIM_NONE;
}

static inline s32 unpackPosition(const mdl::Geometry& g, int q, int k) {
	const int pe = g.h->posExp;
	return g.h->offset[k] + (pe >= 0 ? q * (1 << pe) : q >> -pe);
}

#ifndef ARM9
static inline s32 posAt(const mdl::Geometry& g, int v, int k) {
	return unpackPosition(g, g.pos[v][k], k);
}

#endif

static void geometryBounds(const mdl::Geometry& g, s32* lo, s32* hi) {
	if (!g.h->numVerts) return;
#ifdef ARM9
	modelBounds16(g.pos, g.h->numVerts, lo, hi);
	for (int k = 0; k < 3; ++k) {
		lo[k] = unpackPosition(g, lo[k], k);
		hi[k] = unpackPosition(g, hi[k], k);
	}
#else
	for (int v = 0; v < g.h->numVerts; ++v)
		for (int k = 0; k < 3; ++k) {
			const s32 q = posAt(g, v, k);
			if (!v || q < lo[k]) lo[k] = q;
			if (!v || q > hi[k]) hi[k] = q;
		}
#endif
}

// ----------------------------------------------------------------------------
// Compile (one list per atomic). The list sets the material registers itself:
// DIF_AMB (diffuse = material colour, ambient = 5/8 of it) is patchable for
// the body colours, every vertex carries its NORMAL (light0 = the car light).
// ----------------------------------------------------------------------------
static const TexEntry* texFor(const Model& m, const char* name) {
	if (!name[0]) return nullptr;
	return static_cast<const TexEntry*>(vehicleMaterial(s_tex, m.tex, m.numTex, textureHash(name), TEX_READY));
}

static inline u32 difAmb(u16 c) {
	const u16 a = (u16)((((c & 31) * 5 >> 3)) | (((c >> 5 & 31) * 5 >> 3) << 5) | (((c >> 10 & 31) * 5 >> 3) << 10));
	return (u32)c | (u32)a << 16;
}

struct StagedPart {
	u32* data;
	u32 bytes;
};

static bool compilePart(Model* m, Part& p, const mdl::Geometry& geo, int e,
                        mem::Scratch& scratch, StagedPart& staged) {
	// At most four parameters and three packed commands per vertex.
	const u32 cap = geo.h->numIndices * 5 + geo.h->numMaterials * 8 + 8;
	// Store the original alpha and word offset after the DMA payload.
	const u32 metadata=geo.h->numMaterials+1;
	u32* buf = (u32*)scratch.alloc((cap+metadata)*4);
	if (!buf) return false;
	gx::ListBuilder dl(buf, cap);
	gx::VertexState previous;
	gx::VertexCache<32> cache(previous, geo.pos, geo.h, e);
	dl.cmd(gx::CMD_SPE_EMI, 0);
	const int nv = geo.h->numVerts, ue = geo.h->uvExp;
	uint32_t tris = 0;
	p.numPatch = 0;
	for (int mi = 0; mi < geo.h->numMaterials; mi++) {
		const ds::GeometryMaterial& mat = geo.mats[mi];
		const bool remap=m && geo.uv && !strncasecmp(mat.texture,"remap",5);
		const TexEntry* te = m && !remap ? texFor(*m, mat.texture) : nullptr;
		const int alpha = mat.alpha >= 248 ? 31 : (mat.alpha >> 3) | 1;
		dl.cmd(gx::CMD_POLYGON_ATTR, POLY_ALPHA(alpha) | POLY_CULL_BACK | POLY_FOG | POLY_FORMAT_LIGHT0 |
		                                 (alpha < 31 ? POLY_ID(3) : 0));
		buf[cap+mi]=((u32)alpha<<24)|(dl.words()-1);
		dl.cmd(gx::CMD_TEXIMAGE_PARAM, te ? te->param : 0);
		if (remap) {
			// Packed commands may insert a header between consecutive parameters.
			// Keep both deltas in the unused high bits of the opacity offset.
			const unsigned texAt=dl.words()-1;
			dl.cmd(gx::CMD_PLTT_BASE,0);
			const unsigned attr=buf[cap+mi]&0xffffff;
			if (attr>=65536) return false;
			buf[cap+mi]|=(texAt-attr)<<16 | (dl.words()-1-attr)<<20;
			m->hasRemap=true;
		} else if (te && te->hasPal) dl.cmd(gx::CMD_PLTT_BASE, te->pal);
		u16 col = mat.color;
		uint8_t kind = 0;
		if (col == COL_PRIMARY) kind = PATCH_PRIMARY;
		else if (col == COL_SECONDARY) kind = PATCH_SECONDARY;
		else if (col == COL_THIRD || col == COL_FOURTH) {
			kind = col == COL_THIRD ? PATCH_THIRD : PATCH_FOURTH;
			if (m) m->extraPaint = true;
		}
		else if (col == COL_LIGHT_FL || col == COL_LIGHT_FR) kind = PATCH_LIGHT_FRONT;
		else if (col == COL_LIGHT_RL || col == COL_LIGHT_RR) kind = PATCH_LIGHT_REAR;
		if (kind && !m) { kind=0; col=0x5294; }
		if (kind) col = 0x6318;   // grey until setColours
		dl.cmd(gx::CMD_DIF_AMB, difAmb(col));
		if (kind && p.numPatch < MAX_PATCH) {
			p.patchAt[p.numPatch] = (uint16_t)(dl.words() - 1);
			p.patchKind[p.numPatch] = kind;
			p.patchBase[p.numPatch++] = mat.color;
		}
		dl.cmd(gx::CMD_BEGIN_VTXS, GL_TRIANGLES);
		const bool uv = remap || (te && geo.uv);
		const int tw = remap ? 128 : te ? te->t->w : 0, th = remap ? 128 : te ? te->t->h : 0;
		const int shift = (ue < 0 ? 0 : ue > 12 ? 12 : ue) + 8;
		const s32 scales[] = {tw << shift, th << shift, -tw * 16, -th * 16};
		const uint32_t end = mat.firstIndex + mat.numIndices;
		for (uint32_t i = mat.firstIndex; i + 2 < end; i += 3) {
			int vi[3];
			for (int k = 0; k < 3; ++k) vi[k] = geo.idx[i+k] < nv ? geo.idx[i+k] : 0;
			u32 texcoords[3];
			if (uv) gx::vehicleTriangleUV(geo.uv, vi, scales, texcoords);
			for (int k = 0; k < 3; ++k) {
				const int v = vi[k];
				cache.emit(dl, v, uv, uv ? texcoords[k] : 0,
				           geo.normal ? geo.normal[v] : 0x1FFu << 20, nullptr);
			}
			tris++;
		}
	}
	const u32 n = dl.finish();
	if (!n) return false;
	buf[cap + metadata - 1] = 0;
	memmove(buf + n, buf + cap, metadata * sizeof(u32));
	staged = { buf, (n + metadata) * 4 };
	p.tris = (uint16_t)tris;
	return true;
}

// ----------------------------------------------------------------------------
// Load (CStreaming::RequestModel + CVehicleModelInfo::SetVehicleComponentFlags)
// ----------------------------------------------------------------------------
// Allow one vehicle to borrow a scratch reservation across texture uploads.
static Model* s_scratchSource;

static bool priorityVehicle(const Model& m) {
	// A scripted warp can put CJ in a still-streaming car. Its passengers
	// need the real seats and doors before they can start their approach.
	if (m.retries) {
		for (int i=0;i<veh::MAX;++i) {
			const auto* v=veh::get(i);
			if (v && (v->scriptOwned || v->status==veh::STATUS_PLAYER) && get(v->model)==&m)
				return true;
		}
	}
	// A delayed aircraft can already be moving under SCM control. Give
	// its retry access to the same eviction policy as dispatched vehicles.
	return m.dispatch || (m.info.type==vehdata::VEH_PLANE && m.retries) ||
	       (player::g.wantedLevel && scm::TrafficRules::policeModel(m.info.modelId));
}

static void releaseSource(Model& m) {
	mdl::free((mdl::Model*)m.view);
	if (s_scratchSource == &m) {
		mem::releaseScratchTail(m.blob);
		s_scratchSource = nullptr;
	} else mem::free(m.blob);
	m.view = m.blob = nullptr;
}

static void releasePayload(Model& m) {
	for (auto& t:m.remaps) {
		if (t) releaseTex(t-1);
		t=0;
	}
	m.currentRemap=0;
	m.hasRemap=false;
	m.mountsPresent=0;
	for (int i = 0; i < m.numParts; i++) mem::free(m.parts[i].list);
	for (int k = 0; k < m.numTex; k++) releaseTex(m.tex[k]);
	releaseSource(m);
	if (m.state == STATE_READY) s_stats.listBytes -= m.listBytes;
	m.numParts = m.numAnimM = m.numTex = 0;
	m.listBytes = 0;
	m.wheelPart = -1;
}

static void freeModel(Model& m) {
	releasePayload(m);
	m = {};
}

// One display list per resident upgrade, shared across vehicles and VM requests.
struct CachedPart {
	Upgrade mesh;
	uint8_t part;
};
static CachedPart parts[16];
const Upgrade* upgrade(int part) {
	if (part) for (const auto& entry:parts) if (entry.part==part) return &entry.mesh;
	return nullptr;
}

static bool loadUpgrade(int part,Upgrade& out) {
	const char* name=scm::partName(part);
	if (!name) return false;
	char file[32];
	snprintf(file,sizeof file,"%s.dff",name);
	const auto& pack=streaming::g_models;
	ds::PackEntry entry;
	if (!pack.find(file,entry)) {
		// The converted archive lacks the second Uranus spoiler.
		if (strcmp(name,"spl_c_u_b") || !pack.find("spl_a_u_b.dff",entry)) return false;
	}
	mem::Scratch scratch;
	if (entry.size>16384) return false;
	void* blob=scratch.alloc(entry.size);
	if (!blob || !pack.read(entry.offset,blob,entry.size)) return false;
	auto* model=mdl::load(blob);
	if (!model) return false;
	Part p{};
	StagedPart staged{};
	if (model->numGeoms==1 && model->geoms[0].h->numVerts && compilePart(nullptr,p,model->geoms[0],0,scratch,staged)) {
		s32 lo[3],hi[3];
		geometryBounds(model->geoms[0],lo,hi);
		auto* list=(u32*)mem::alloc(staged.bytes,mem::TAG_MODEL);
		if (!list && world::releaseRam(staged.bytes,false,true))
			list=(u32*)mem::alloc(staged.bytes,mem::TAG_MODEL);
		if (list) {
			memcpy(list,staged.data,staged.bytes);
			gx::flushList(list);
			out={list,p.tris,uint16_t((hi[2]-lo[2])/2)};
		}
	}
	mdl::free(model);
	return out.list!=nullptr;
}

static uint8_t requestRemap(const Model& m,int index) {
	char file[40];
	snprintf(file,sizeof file,"%.24s%d.txd",m.info.txd,index+1);
	const auto& pack=streaming::g_models;
	ds::PackEntry pe;
	struct { ds::TxdHeader header; ds::TxdEntry tex; } dir;
	if (!pack.find(file,pe) || pe.size<sizeof dir || !pack.read(pe.offset,&dir,sizeof dir) ||
	    dir.header.magic!=DS_FOURCC('D','T','X','D') || dir.header.count!=1 ||
	    dir.tex.offset>pe.size || dir.tex.size>pe.size-dir.tex.offset || dir.tex.size<sizeof(ds::TexHeader)) return 0;
	dir.tex.name[31]=0;
	const Dir d={nullptr,&pack,pe.offset,1,&dir.tex};
	world::releaseRam(dir.tex.size,false,true);
	const auto t=requestTex(d,textureHash(file),dir.tex.name,textureHash(dir.tex.name));
	return t==NONE ? 0 : t+1;
}

void streamTuning(const uint8_t* requests) {
	uint8_t wanted[25], paints[MAX_MODELS]{};
	memcpy(wanted,requests,sizeof wanted);
	auto mark=[&](unsigned p) {
		if (p && p<=194) wanted[(p-1)/8]|=1u<<((p-1)%8);
	};
	// Keep linked resources while either side is explicitly requested.
	for (unsigned i=0;i<sizeof wanted;++i)
		for (unsigned bits=requests[i];bits;bits&=bits-1)
			mark(scm::pairedPart(8*i+__builtin_ctz(bits)+1));
	for (int i=0;i<veh::MAX;++i) {
		const auto* v=veh::get(i);
		if (!v || v->status==veh::STATUS_WRECKED) continue;
		if (!ready(v->model)) {
			// A script can fit upgrades immediately after CREATE_CAR. Stream
			// the chassis first so its larger allocation is not fragmented.
			if (auto* m=get(v->model); m && m->retries && (v->playerOwned || v->scriptOwned) &&
			    (v->paintApplied || v->mods.fitted[2] || v->mods.fitted[12])) m->dispatch=true;
			continue;
		}
		if (v->paintApplied && v->paintIndex<3) paints[v->model]|=1<<v->paintIndex;
		for (auto p:v->mods.fitted) if (p) { mark(p); mark(scm::pairedPart(p)); }
	}
	CachedPart* empty=nullptr;
	for (auto& e:parts) {
		if (e.part) {
			const int n=e.part-1;
			auto& bits=wanted[n/8];
			if (bits&(1u<<(n%8))) { bits&=~(1u<<(n%8)); continue; }
			mem::free(e.mesh.list);
			e={};
		}
		empty=&e;
	}
	// Release unused dictionaries before staging one archive entry per update.
	static uint32_t nextPaint;
	bool busy=false;
	for (int i=0;i<MAX_MODELS;++i) {
		auto& m=s_models[i];
		for (int j=0;j<3;++j) {
			auto& t=m.remaps[j];
			if (!(paints[i]&(1<<j))) {
				if (t) { applyPaint(m,-1); releaseTex(t-1); t=0; }
			} else if (m.hasRemap && !busy && int32_t(s_frame-nextPaint)>=0 && (!t || (s_tex[t-1].state==TEX_FAILED && !(s_frame%60)))) {
				if (t) releaseTex(t-1);
				t=requestRemap(m,j);
				nextPaint=s_frame+(t ? 1 : 12);
				busy=true;
			}
		}
	}
	// Failed allocations must not retry a disk read every frame or starve
	// other requested models when the STREAM heap is fragmented.
	static uint8_t cursor;
	static uint32_t retry;
	if (!empty || busy || int32_t(s_frame-retry)<0) return;
	for (unsigned k=0;k<sizeof wanted;++k) {
		const unsigned i=(cursor+k)%sizeof wanted;
		if (!wanted[i]) continue;
		const unsigned part=i*8+__builtin_ctz(wanted[i])+1;
		if (loadUpgrade(part,empty->mesh)) empty->part=part;
		else retry=s_frame+8;
		cursor=(i+1)%sizeof wanted;
		return;
	}
}

// A single vehicle model can be drawn with different paint in the same frame.
// FIFO DMA has completed before another instance patches the shared words.
bool paintReady(int handle,int paint) {
	const auto* m=get(handle);
	const int t=m && unsigned(paint)<3 ? m->remaps[paint] : 0;
	return t && s_tex[t-1].state==TEX_READY;
}

void applyPaint(Model& m,int paint) {
	if (!m.hasRemap) return;
	int t=unsigned(paint)<3 ? m.remaps[paint] : 0;
	if (t && (s_tex[t-1].state!=TEX_READY || s_tex[t-1].t->w!=128 || s_tex[t-1].t->h!=128)) t=0;
	if (m.currentRemap==t) return;
	m.currentRemap=t;
	for (int i=0;i<m.numParts;++i) {
		auto* list=m.parts[i].list;
		for (const u32* p=list+1+list[0];*p;++p) {
			const unsigned tex=(*p>>16)&15, pal=(*p>>20)&15;
			if (!tex) continue;
			auto* attr=list+(*p&0xffff);
			attr[tex]=t ? s_tex[t-1].param : 0;
			attr[pal]=t ? s_tex[t-1].pal : 0;
			DC_FlushRange(attr+tex,4*(pal-tex+1));
		}
	}
}

void init() {
	for (auto& e:parts) {
		if (e.part) mem::free(e.mesh.list);
		e={};
	}
	for (Model& m : s_models)
		if (!m.refs && m.state != STATE_FREE) freeModel(m);
}

enum LoadResult { LOAD_OK, LOAD_RETRY, LOAD_FAIL };

static LoadResult startLoad(Model& m) {
	openGeneric();
	s_stats.loads++;
	const Pack& pack = m.cutsceneName[0] ? streaming::g_cutscene : streaming::g_models;
	const char* const base = m.cutsceneName[0] ? m.cutsceneName : m.info.model;
	char name[40];
	snprintf(name, sizeof name, "%.24s.dff", base);
	ds::PackEntry de;
	if (!pack.find(name, de)) {
		hud::log("\x1b[33mveh: %s missing\x1b[39m", name);
		return LOAD_FAIL;
	}
	// a ~40 KB DMDL in a full / fragmented STREAM heap (the map streams
	// into it too) is not a broken model: it failed the vehicle outright,
	// so spawns and traffic cars vanished at random. Try again shortly.
	m.blob = pack.load(de, mem::TAG_MODEL);
	// The parsed view is a separate allocation. Requiring another 16 KiB
	// contiguous with the blob needlessly evicts nearby map models.
	if (!m.blob && world::releaseRam(de.size,false,m.retries && priorityVehicle(m))) m.blob = pack.load(de, mem::TAG_MODEL);
	if (!m.blob && !s_scratchSource && de.size <= 40 * 1024) {
		m.blob = mem::reserveScratchTail(de.size);
		if (m.blob) {
			s_scratchSource = &m;
			if (!pack.read(de.offset, m.blob, de.size)) {
				releaseSource(m);
				return LOAD_RETRY;
			}
		}
	}
	if (s_scratchSource == &m && priorityVehicle(m))
		world::releaseRam(8192, true);
	mdl::Model* view = m.blob ? mdl::load(m.blob) : nullptr;
	if (m.blob && !view && world::releaseRam(16384,priorityVehicle(m))) view = mdl::load(m.blob);
	m.view = view;
	if (!view) {
		releaseSource(m);
		return LOAD_RETRY;
	}
	// model TXD directory (entries only)
	Dir dir = {};
	const char* const txd = m.cutsceneName[0] ? m.cutsceneName : m.info.txd;
	snprintf(name, sizeof name, "%.24s.txd", txd);
	ds::PackEntry pe;
	ds::TxdHeader th;
	mem::Scratch scratch;
	if (pack.find(name, pe) && pack.read(pe.offset, &th, sizeof th) &&
	    th.magic == DS_FOURCC('D', 'T', 'X', 'D') && th.count) {
		ds::TxdEntry* e = (ds::TxdEntry*)scratch.alloc(sizeof(ds::TxdEntry) * th.count);
		if (e && pack.read(pe.offset + sizeof th, e, sizeof(ds::TxdEntry) * th.count))
			dir = { nullptr, &pack, pe.offset, th.count, e };
	}
	const uint32_t txdHash = textureHash(txd);
	m.numTex = 0;
	for (int g = 0; g < view->numGeoms; g++) {
		const mdl::Geometry& geo = view->geoms[g];
		for (int mi = 0; mi < geo.h->numMaterials; mi++) {
			const char* tn = geo.mats[mi].texture;
			if (!tn[0] || m.numTex >= (int)(sizeof m.tex / sizeof m.tex[0])) continue;
			const uint32_t h = textureHash(tn);
			if (!vehicleMaterial(s_tex, m.tex, m.numTex, h, 0))
				m.tex[m.numTex++] = requestTex(dir, txdHash, tn, h);
		}
	}
	return LOAD_OK;
}

static bool finishLoad(Model& m) {
	mdl::Model* view = (mdl::Model*)m.view;
	const ds::ModelHeader* hdr = (const ds::ModelHeader*)m.blob;
	const ds::ModelFrame* sf = (const ds::ModelFrame*)(hdr + 1);
	const int nf = view->numFrames;
	mem::Scratch scratch;
	float* W = (float*)scratch.alloc(sizeof(float) * 12 * (nf ? nf : 1));
	float* L = (float*)scratch.alloc(sizeof(float) * 12 * (nf ? nf : 1));
	uint8_t* done = (uint8_t*)scratch.alloc(nf ? nf : 1);
	if (!W || !L || !done) return false;
	memset(done, 0, nf);
	for (int i = 0; i < nf; i++) local(view->frames[i], L + i * 12);
	// frames come parent-first in RW clumps; the loop tolerates either order
	for (int pass = 0; pass < 8; pass++)
		for (int i = 0; i < nf; i++) {
			if (done[i]) continue;
			const int par = view->frames[i].parent;
			if (par < 0 || par >= nf) { memcpy(W + i * 12, L + i * 12, 48); done[i] = 1; }
			else if (done[par]) { mul(L + i * 12, W + par * 12, W + i * 12); done[i] = 1; }
		}
	// dummies (CVehicleModelInfo::m_pVehicleStruct->m_avDummyPos, wheel posns)
	int wheelFrame[NUM_WHEELS] = { -1, -1, -1, -1 };
	for (int i = 0; i < nf; i++) {
		char n[25];
		memcpy(n, sf[i].name, 24);
		n[24] = 0;
		for (char* c = n; *c; c++) if (*c >= 'A' && *c <= 'Z') *c += 32;
		const float* p = W + i * 12 + 9;
		static const char* const mounts[]={"ug_bonnet","ug_bonnet_left","ug_spoiler","ug_wing_left",
			"ug_frontbullbar","ug_backbullbar","ug_lights","ug_roof","ug_nitro","ug_bonnet_right",
			"ug_wing_right","bump_front_dummy","bump_rear_dummy","exhaust"};
		for (unsigned k=0;k<14;++k) if (!strcmp(n,mounts[k])) {
			for (int axis=0;axis<3;++axis) m.mounts[k][axis]=int16_t(p[axis]*256);
			m.mountsPresent|=1u<<k;
			break;
		}
		if (!strcmp(n, "wheel_lf_dummy")) wheelFrame[WHEEL_FL] = i;
		else if (!strcmp(n, "wheel_lb_dummy")) wheelFrame[WHEEL_RL] = i;
		else if (!strcmp(n, "wheel_rf_dummy")) wheelFrame[WHEEL_FR] = i;
		else if (!strcmp(n, "wheel_rb_dummy")) wheelFrame[WHEEL_RR] = i;
		else if (!strcmp(n, "ped_frontseat")) { m.seat[0] = -p[0]; m.seat[1] = p[1]; m.seat[2] = p[2]; }
		else if (!strcmp(n, "ped_backseat")) { memcpy(m.rearSeat, p, sizeof m.rearSeat); m.hasRearSeat = true; }
		else if (!strcmp(n, "exhaust")) memcpy(m.exhaust, p, 12);
		else if (!strcmp(n, "engine")) memcpy(m.engine, p, 12);
		else if (!strcmp(n, "headlights") || (!strcmp(n, "boat_lights") && !m.hasHead)) { memcpy(m.headlight, p, 12); m.hasHead = true; }
		else if (!strcmp(n, "taillights")) { memcpy(m.taillight, p, 12); m.hasTail = true; }
		else if (!strcmp(n, "wheel_front")) { wheelFrame[WHEEL_FL] = wheelFrame[WHEEL_FR] = i; m.bikeWheels = true; }
		else if (!strcmp(n, "wheel_rear")) { wheelFrame[WHEEL_RL] = wheelFrame[WHEEL_RR] = i; m.bikeWheels = true; }
		Variant v;
		bool dummy;
		const Comp c = classify(n, v, dummy);
		if (dummy && c != COMP_NONE) {
			memcpy(m.hinge[c], p, 12);
			toGx(W + i * 12, m.hingeM[c]);
		}
	}
	for (int w = 0; w < NUM_WHEELS; w++)
		if (wheelFrame[w] >= 0) memcpy(m.wheelPos[w], W + wheelFrame[w] * 12 + 9, 12);
	// missing rear dummies (some 4x4s name them differently): mirror the front
	for (int w = 0; w < NUM_WHEELS; w++)
		if (wheelFrame[w] < 0) {
			const int o = w == WHEEL_FL ? WHEEL_FR : w == WHEEL_FR ? WHEEL_FL : w == WHEEL_RL ? WHEEL_RR : WHEEL_RL;
			m.wheelPos[w][0] = -m.wheelPos[o][0];
			m.wheelPos[w][1] = m.wheelPos[o][1];
			m.wheelPos[w][2] = m.wheelPos[o][2];
		}
	m.wheelRadius[0] = m.info.wheelScaleF * 0.5f;
	m.wheelRadius[1] = m.info.wheelScaleR * 0.5f;

	// vertex scale for the whole model (buses / trucks exceed +-8 m)
	s32 maxAbs = 1;
	for (int g = 0; g < view->numGeoms; g++) {
		if (!view->geoms[g].h->numVerts) continue;
		s32 lo[3], hi[3];
		geometryBounds(view->geoms[g], lo, hi);
		for (int k = 0; k < 3; k++) {
			if (-lo[k] > maxAbs) maxAbs = -lo[k];
			if (hi[k] > maxAbs) maxAbs = hi[k];
		}
	}
	int e = 0;
	while ((maxAbs >> e) > 32767) e++;
	m.scaleExp = (int8_t)e;

	for (int k = 0; k < 3; k++) { m.bmin[k] = 1e9f; m.bmax[k] = -1e9f; }
	m.numParts = 0;
	m.wheelPart = -1;
	float wheelGeomR = 0.0f;
	StagedPart staged[MAX_PARTS];
	uint8_t order[MAX_PARTS];
	if (view->numAtomics > MAX_PARTS) return false;
	for (int a = 0; a < view->numAtomics; a++) {
		const ds::ModelAtomic& at = view->atomics[a];
		if (at.geometry >= view->numGeoms || at.frame >= nf) return false;
		Part& p = m.parts[m.numParts];
		p = {};
		p.hinge = -1;
		// component + variant: the nearest named ancestor decides
		Comp comp = COMP_NONE;
		Variant var = VAR_ANY;
		int hinge = -1;
		for (int f = at.frame; f >= 0 && f < nf; f = view->frames[f].parent) {
			Variant v;
			bool dummy;
			const char* name = sf[f].name;
			if (!strncmp(name,"extra",5) && name[5]>='1' && name[5]<='6' && !name[6])
				p.extra = 1u << (name[5]-'1');
			const Comp c = classify(sf[f].name, v, dummy);
			if (dummy) {
				if (c != COMP_NONE && hinge < 0 && (comp == COMP_NONE || comp == c)) { hinge = f; if (comp == COMP_NONE) comp = c; }
				continue;
			}
			if (c != COMP_NONE && comp == COMP_NONE) comp = c;
			if (v != VAR_ANY && var == VAR_ANY) var = v;
		}
		// Cutscene cars have a separate mesh per wheel under its own node.
		if (comp == COMP_WHEEL && m.cutsceneName[0] && wheelFrame[WHEEL_FL] < 0) comp = COMP_NONE;
		if (comp == COMP_WHEEL) hinge = -1;
		const bool moving = comp >= COMP_DOOR_LF && comp <= COMP_BOOT && hinge >= 0;
		// animated frames on the way to the root: inner (nearest) and outer
		int animF[2] = { -1, -1 };
		Anim animK[2] = { ANIM_NONE, ANIM_NONE };
		Vis vis = VIS_ALWAYS;
		for (int f = at.frame, n = 0; !moving && comp != COMP_WHEEL && f >= 0 && f < nf && n < 2; f = view->frames[f].parent) {
			Vis fv;
			Anim an = animOf(sf[f].name, fv);
			// Separate CPlane struts and non-instanced aerobatic wheels.
			// Retain their model-space transforms without using extra anim slots.
			if (m.info.type==vehdata::VEH_PLANE && (!strcasecmp(sf[f].name,"gear_l") ||
			    !strcasecmp(sf[f].name,"gear_r") || !strcasecmp(sf[f].name,"wheel_l") ||
			    !strcasecmp(sf[f].name,"wheel_r") || !strcasecmp(sf[f].name,"wheel_lm_dummy") ||
			    !strcasecmp(sf[f].name,"wheel_rm_dummy"))) vis=VIS_GEAR;
			const int id=m.info.modelId;
			if ((id==406 || id==443 || id==486 || id==525 || id==530 || id==592) &&
			    !strcasecmp(sf[f].name,"misc_a")) an=ANIM_MOVABLE;
			if (an == ANIM_NONE) continue;
			if (fv != VIS_ALWAYS) vis = fv;
			animF[n] = f;
			animK[n++] = an;
		}
		if (animF[1] < 0 && animF[0] >= 0) {   // one: it is the outer
			animF[1] = animF[0]; animK[1] = animK[0];
			animF[0] = -1; animK[0] = ANIM_NONE;
		}
		if (animF[1] >= 0 && m.numAnimM + 2 > MAX_ANIM_M) animF[0] = animF[1] = -1;
		static const float I[12] = { 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0 };
		float below[12];
		p.vis = vis;
		if (animF[1] >= 0) {
			// outer: model space matrix; inner: its frame chain up to the outer;
			// below: part frame chain up to the innermost anim frame
			p.anim1 = animK[1];
			p.m1 = (int8_t)m.numAnimM;
			toGx(W + animF[1] * 12, m.animM[m.numAnimM++]);
			const int stop = animF[0] >= 0 ? animF[0] : animF[1];
			if (animF[0] >= 0) {
				float mid[12];
				memcpy(mid, I, sizeof mid);
				for (int f = animF[0]; f >= 0 && f != animF[1]; f = view->frames[f].parent) mul(mid, L + f * 12, mid);
				p.anim2 = animK[0];
				p.m2 = (int8_t)m.numAnimM;
				toGx(mid, m.animM[m.numAnimM++]);
			}
			memcpy(below, I, sizeof below);
			for (int f = at.frame; f >= 0 && f != stop; f = view->frames[f].parent) mul(below, L + f * 12, below);
		} else if (moving) {
			// part frame -> hinge, excluding the hinge's own transform
			memcpy(below, I, sizeof below);
			for (int f = at.frame; f >= 0 && f != hinge; f = view->frames[f].parent) mul(below, L + f * 12, below);
			p.hinge = (int8_t)hinge;
		} else if (comp == COMP_WHEEL) {
			memcpy(below, I, sizeof below);
		} else {
			memcpy(below, W + at.frame * 12, sizeof below);
		}
		p.identity = isIdentity(below);
		toGx(below, p.below);
		p.comp = comp;
		p.variant = var;
		const mdl::Geometry& geo = view->geoms[at.geometry];
		if (!compilePart(&m, p, geo, e, scratch, staged[m.numParts])) return false;
		// Preserve the original draw order, but allocate the largest lists first.
		int slot = m.numParts;
		while (slot && staged[order[slot - 1]].bytes < staged[m.numParts].bytes) {
			order[slot] = order[slot - 1];
			--slot;
		}
		order[slot] = m.numParts;
		// bounds: geometry box corners through the part's model-space matrix
		s32 lo[3] = { INT32_MAX, INT32_MAX, INT32_MAX }, hi[3] = { INT32_MIN, INT32_MIN, INT32_MIN };
		geometryBounds(geo, lo, hi);
		if (comp == COMP_WHEEL) {
			m.wheelPart = m.numParts;
			wheelGeomR = (float)(hi[2] - lo[2]) * (0.5f / 4096.0f);
		} else if (var != VAR_DAM && geo.h->numVerts && p.anim1 != ANIM_ROTOR && p.anim1 != ANIM_ROTOR2 &&
		           p.anim1 != ANIM_PROP) {   // rotor discs / propellers would blow the body spheres up
			const float* M = W + at.frame * 12;
			for (int c = 0; c < 8; c++) {
				const float q[3] = { (float)(c & 1 ? hi[0] : lo[0]) / 4096.0f, (float)(c & 2 ? hi[1] : lo[1]) / 4096.0f,
				                     (float)(c & 4 ? hi[2] : lo[2]) / 4096.0f };
				for (int k = 0; k < 3; k++) {
					const float w = q[0] * M[k] + q[1] * M[3 + k] + q[2] * M[6 + k] + M[9 + k];
					if (w < m.bmin[k]) m.bmin[k] = w;
					if (w > m.bmax[k]) m.bmax[k] = w;
				}
			}
		}
		m.numParts++;
	}
	for (int k = 0; k < 2; k++) {
		float s = wheelGeomR > 0.05f ? m.wheelRadius[k] / wheelGeomR : 1.0f;
		m.wheelScaleQ24[k] = (int32_t)((s < 0.5f ? 0.5f : s > 2.0f ? 2.0f : s) * 16777216.0f);
	}
	if (m.bmin[0] > m.bmax[0])
		for (int k = 0; k < 3; k++) { m.bmin[k] = -1.0f; m.bmax[k] = 1.0f; }
	// Return the contiguous DMDL block before allocating the chassis.
	releaseSource(m);
	for (int k = 0; k < m.numParts; ++k) {
		const int i = order[k];
		Part& part = m.parts[i];
		const u32 bytes = staged[i].bytes;
		part.list = (u32*)mem::alloc(bytes, mem::TAG_MODEL);
		if (!part.list && world::releaseRam(bytes, priorityVehicle(m))) part.list = (u32*)mem::alloc(bytes, mem::TAG_MODEL);
		if (!part.list) return false;
		memcpy(part.list, staged[i].data, bytes);
		gx::flushList(part.list);
		m.listBytes += bytes;
	}
	s_stats.listBytes += m.listBytes;
	m.curPrim = m.curSec = 0xFFFF;
	m.curLights = 0xFF;
	hud::log("veh %.12s: %d parts %luK", m.info.model, m.numParts, (unsigned long)(m.listBytes >> 10));
	return m.numParts > 0;
}

int request(int vehIndex, const char* cutsceneName) {
	if (cutsceneName && strlen(cutsceneName) >= sizeof s_models[0].cutsceneName) return -1;
	const char* model = cutsceneName ? cutsceneName : "";
	for (int i = 0; i < MAX_MODELS; i++)
		if (s_models[i].state != STATE_FREE && s_models[i].vehIndex == vehIndex &&
		    !strcmp(s_models[i].cutsceneName, model) && s_models[i].state != STATE_FAILED) {
			s_models[i].refs++;
			return i;
		}
	int slot = -1;
	for (int i = 0; i < MAX_MODELS && slot < 0; i++)
		if (s_models[i].state == STATE_FREE) slot = i;
	// reuse the oldest unreferenced model
	for (int i = 0; i < MAX_MODELS && slot < 0; i++)
		if (!s_models[i].refs && (slot < 0 || s_models[i].lastUse < s_models[slot].lastUse)) slot = i;
	if (slot < 0) return -1;
	Model& m = s_models[slot];
	if (m.state != STATE_FREE) freeModel(m);
	m = {};
	if (!vehdata::read(vehIndex, m.info)) return -1;
	snprintf(m.cutsceneName, sizeof m.cutsceneName, "%s", model);
	m.vehIndex = (int16_t)vehIndex;
	m.refs = 1;
	m.state = STATE_PENDING;
	m.lastUse = s_frame;
	return slot;
}

void release(int h) {
	Model* m = get(h);
	if (m && m->refs) {
		m->refs--;
		m->lastUse = s_frame;
		// Scene-only assets have no street users after the last instance.
		if (!m->refs && (m->cutsceneName[0] || m->state != STATE_READY)) freeModel(*m);
	}
}

void update() {
	s_frame++;
	for (Model& m : s_models) {
		if (m.state == STATE_PENDING) {
			if ((int32_t)(s_frame - m.retryAt) < 0) continue;
			const LoadResult r = startLoad(m);
			if (r == LOAD_RETRY && ++m.retries < 40) {
				m.retryAt = s_frame + 15;
			} else {
				if (r == LOAD_RETRY) hud::log("\x1b[33mveh: no RAM for %.12s\x1b[39m", m.info.model);
				m.state = r == LOAD_OK ? STATE_TEXTURES : STATE_FAILED;
			}
			break;   // one DMDL read per frame
		}
		if (m.state == STATE_TEXTURES) {
			bool staged = false;
			for (int k = 0; k < m.numTex && !staged; k++) staged = m.tex[k] != NONE && s_tex[m.tex[k]].state == TEX_STAGED;
			if (staged) continue;
			if (finishLoad(m)) m.state = STATE_READY;
			else {
				// Never expose a partial car or keep its allocations across retries.
				releasePayload(m);
				m.state = ++m.retries < 40 ? STATE_PENDING : STATE_FAILED;
				m.retryAt = s_frame + (m.retries == 1 ? 1 : 15);
			}
			break;
		}
	}
	uint16_t n = 0, r = 0, t = 0, f = 0;
	u32 vram = 0;
	for (const Model& m : s_models) {
		n += m.state != STATE_FREE;
		r += m.state == STATE_READY;
	}
	for (const TexEntry& te : s_tex) {
		t += te.state == TEX_READY;
		f += te.state == TEX_FAILED;
		if (te.state == TEX_READY) vram += te.t->vramBytes;
	}
	s_stats.models = n;
	s_stats.ready = r;
	s_stats.textures = t;
	s_stats.texFailed = f;
	s_stats.texVram = vram;
}

// callList waits for FIFO DMA. Restore shared lists immediately after each faded draw.
void setOpacity(Model& m,unsigned alpha) {
	for (int i=0;i<m.numParts;++i) {
		u32* list=m.parts[i].list;
		for (const u32* p=list+1+list[0];*p;++p) {
			auto& attr=list[*p&0xffff];
			const unsigned base=*p>>24;
			const unsigned level=(base*alpha+254)/255;
			attr=(attr&~(POLY_ALPHA(31)|POLY_ID(63))) | POLY_ALPHA(level) | (level<31 ? POLY_ID(3) : 0);
			DC_FlushRange(&attr,4);
		}
	}
}

void setColours(Model& m, u16 prim, u16 sec, bool lightsOn, u16 third, u16 fourth) {
	const uint8_t lights = lightsOn ? 1 : 0;
	if (prim == m.curPrim && sec == m.curSec && lights == m.curLights &&
	    third == m.curThird && fourth == m.curFourth) return;
	m.curThird = third;
	m.curFourth = fourth;
	m.curPrim = prim;
	m.curSec = sec;
	m.curLights = lights;
	static_assert(MAX_PATCH <= 32 && PATCH_PRIMARY == 1 && PATCH_SECONDARY == 2 &&
	              PATCH_THIRD == 3 && PATCH_FOURTH == 4 && PATCH_LIGHT_FRONT > 4 && PATCH_LIGHT_REAR > 4);
	const u16 colours[] = { prim, sec, third, fourth, (u16)(lightsOn ? 0x7FFF : 0x4210) };
	for (int i = 0; i < m.numParts; i++) {
		Part& p = m.parts[i];
		if (!p.numPatch) continue;
		unsigned dirty = gxPaintWords(p.list, p.patchAt, p.patchKind, p.numPatch, colours);
		while (dirty) {
			DC_FlushRange(p.list + p.patchAt[__builtin_ctz(dirty)], sizeof(u32));
			dirty &= dirty - 1;
		}
	}
}

}
