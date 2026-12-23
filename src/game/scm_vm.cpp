#include "game/contact_geometry.h"
#include "game/particles.h"
#include "game/text/key.h"
#include "../../engine/hash.h"
#include "game/scm_vm.h"
#include "game/tuning.h"
#include "game/ped_types.h"

#include <ctype.h>
#include <math.h>
#include <new>
#include <initializer_list>
#include <stdlib.h>
#include <string.h>

namespace scm {
#ifdef SCM_TEST_COVERAGE
bool observed[0xA4F]{};
#endif

#include "game/scm_opcodes_table.inc"

static constexpr float DEG_TO_RAD = 3.14159265358979323846f / 180.0f;
#include "game/scm_world_data.inc"
static_assert(sizeof(tagXYZ8)/sizeof(tagXYZ8[0]) == 100);

#include "game/scm_shops.inc"
#include "game/scm_car_mods.inc"
static_assert(sizeof(upgrades)/sizeof(upgrades[0])==194);

const char* partName(int p) { return p>=1 && p<=194 ? upgrades[p-1].name : nullptr; }
int pairedPart(int p) { return p>=1 && p<=194 ? modPairs[p-1] : 0; }
int partSlot(int p) { return p>=1 && p<=194 ? upgrades[p-1].slot : -1; }
int paintCount(int model) { return model>=400 && model<=611 ? paintjobCounts[model-400] : 0; }

int Vm::upgradeId(int model) {
	if (model>=0) return model>=1000 && model<=1193 ? model : -1;
	char name[25];
	if (!usedObjectName(model,name)) return -1;
	for (char& c:name) {
		if (!c) break;
		c=tolower((unsigned char)c);
	}
	for (int i=0; i<194; ++i) if (!strcmp(name,upgrades[i].name)) return 1000+i;
	return -1;
}

static int availableUpgrade(int model,int slot,int required=-1) {
	if (model<400 || model>611 || (unsigned)slot>=17) return -1;
	for (unsigned i=modOffsets[model-400]; i<modOffsets[model-399]; ++i) {
		const int index=compatibleMods[i];
		if (upgrades[index].slot==slot && (required<0 || index+1000==required)) return index+1000;
	}
	return -1;
}

// Share fitting and compatibility rules between ADD_VEHICLE_MOD and BUY_ITEM.
int Vm::fitUpgrade(int car, int model) {
	if (!m_host || car<1 || car>MAX_SCRIPT_CARS || model<1000 || model>1193) return -1;
	const int slot=upgrades[model-1000].slot;
	auto* mods=m_host->carMods(car);
	if (!mods || availableUpgrade(m_host->carInfo(car).model,slot,model)<0) return -1;
	auto& part=mods->fitted[slot];
	if (slot==8 && part!=model-999)
		mods->boostTicks=model==1009 ? 120 : model==1008 ? 300 : 600;
	part=model-999;
	m_host->wakeCar(car);
	return (car-1)*17+slot+1;
}

static constexpr float RAD_TO_DEG = 180.0f / 3.14159265358979323846f;

static uint8_t byte(int v) { return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v); }

static void formatGxt(const char* source,const int32_t* numbers,unsigned count,const char* insert,
                      char* out,unsigned capacity) {
	if (!capacity) return;
	unsigned used = 0, arg = 0;
	while (*source && used + 1 < capacity) {
		if (source[0] == '~' && source[1] && source[2] == '~') {
			if (source[1] == 'n' || source[1] == 'N') {
				out[used++] = '\n';
			} else if (insert && (source[1]=='a' || source[1]=='A')) {
				while (*insert && used+1<capacity) out[used++]=*insert++;
				insert=nullptr;
			} else if (source[1] == '1' && arg < count) {
				const int n = snprintf(out + used, capacity - used, "%ld", (long)numbers[arg++]);
				if (n < 0 || (unsigned)n >= capacity - used) break;
				used += n;
			} else {
				if (used + 3 >= capacity) break;
				memcpy(out + used, source, 3);
				used += 3;
			}
			source += 3;
		} else out[used++] = *source++;
	}
	out[used] = 0;
}

void TextDraw::format(const char* source,char* out,unsigned size) const {
	formatGxt(source,numbers,count<2 ? count : 2,nullptr,out,size);
}

void HudMessage::format(const char* source,const char* insert,char* out,unsigned size) const {
	formatGxt(source,numbers,count<6 ? count : 6,insert,out,size);
}

static void copyLowerName(char dst[12], const char* src) {
	int i = 0;
	for (; i < 11 && src && src[i]; i++)
		dst[i] = (char)tolower((unsigned char)src[i]);
	dst[i] = '\0';
}

static bool eqNoCase(const char* a, const char* b) {
	if (!a || !b) return false;
	while (*a && *b) {
		if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) return false;
		a++; b++;
	}
	return *a == *b;
}

static inline uint16_t le16(const uint8_t* p) {
	return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t le32(const uint8_t* p) {
	return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
	       ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// --- Storage & Paged Bytecode Cache -----------------------------------------

bool Vm::allocStorage(uint32_t globalBytes, bool needPages) {
	if (globalBytes < 64) globalBytes = 64;
	if (globalBytes > 128 * 1024) return false;
	m_globals = (uint8_t*)(m_host ? m_host->allocBytes(globalBytes) : nullptr);
	m_globalsFromHost = m_globals != nullptr;
	if (!m_globals) m_globals = (uint8_t*)malloc(globalBytes);
	if (!m_globals) return false;
	memset(m_globals, 0, globalBytes);
	m_globalBytes = globalBytes;

	if (needPages) {
		const size_t total = (size_t)PAGE_COUNT * PAGE_SIZE;
		m_pageMem = (uint8_t*)(m_host ? m_host->allocBytes(total) : nullptr);
		m_pagesFromHost = m_pageMem != nullptr;
		if (!m_pageMem) m_pageMem = (uint8_t*)malloc(total);
		if (!m_pageMem) {
			if (m_globalsFromHost) m_host->freeBytes(m_globals);
			else free(m_globals);
			m_globals = nullptr;
			m_globalsFromHost = false;
			return false;
		}
		for (int i = 0; i < PAGE_COUNT; i++) {
			m_pages[i].block = UINT32_MAX;
			m_pages[i].lastUse = 0;
			m_pages[i].data = m_pageMem + i * PAGE_SIZE;
		}
	}
	return true;
}

// CStreaming requests are shared by script threads. One bit per owner
// keeps repeated REQUEST_MODEL loops from growing the backend refcount.
void Vm::releaseModels(Thread& t, const int32_t* id) {
	const uint32_t owner = 1u << (&t - m_threads);
	for (auto& r : m_models) {
		if (!(r.owners & owner) || (id && *id != r.id)) continue;
		r.owners &= ~owner;
		if (!r.owners && r.handle >= 0 && m_host) m_host->releaseModel(r.id,r.handle);
	}
}

void Vm::requestModel(Thread& t, int id) {
	if (!m_host) return;
	const uint32_t owner = 1u << (&t - m_threads);
	ModelRequest* free = nullptr;
	for (auto& r : m_models) {
		if (!r.owners) { if (!free) free = &r; continue; }
		if (r.id == id) { r.owners |= owner; return; }
	}
	if (free) *free = {owner,id,Host::ModelBusy,0,false};
}

void Vm::serviceModels() {
	if (!m_host) return;
	// Start at most one new request per tick. Rotate past saturated pools
	// so a pending vehicle cannot prevent a ped or building from loading.
	bool started = false;
	const unsigned first = m_nextModel;
	for (unsigned k=0; k<ModelCapacity; ++k) {
		const unsigned i = (first+k) % ModelCapacity;
		auto& r = m_models[i];
		if (!r.owners) continue;
		if (r.handle == Host::ModelBusy && !started) {
			r.handle = m_host->requestModel(r.id);
			m_nextModel = (i+1) % ModelCapacity;
			started = true;
		}
		const auto state = r.handle == Host::ModelBusy ? Host::Pending :
		                   r.handle < 0 ? Host::Failed : m_host->modelState(r.id,r.handle);
		r.ready = state == Host::Ready;
		if (r.ready) { r.wait = 0; continue; }
		// Never spin on missing assets or an exhausted DS pool. A timeout
		// ends the barrier, but never makes HAS_MODEL_LOADED succeed.
		if (state == Host::Failed || ++r.wait >= 180) {
			if (r.handle >= 0) m_host->releaseModel(r.id,r.handle);
			r.owners = 0;
		}
	}
}

void Vm::releaseLocals(Thread& t) {
	if (!t.active && t.streamSlot>=0 && t.streamSlot<MAX_STREAM_SLOTS) {
		const auto& slot=m_streamSlots[t.streamSlot];
		if (slot.releasePending) unloadStreamedScript(slot.scriptId);
	}
	flushRoute(t,false);
	if (t.sceneTicket && m_host) m_host->cancelScene(t.sceneTicket);
	t.sceneTicket = 0;
	releaseModels(t);
	if (t.locals) m_hud.release(t.locals, t.localCount * sizeof(Param));
	if (t.recording) {
		clearSequence(sequence(t.recording));
		t.recording = 0;
	}
	if (!t.locals || t.locals==t.inlineLocals) return;
	if (t.localsFromHost) m_host->freeBytes(t.locals);
	else free(t.locals);
	t.locals = nullptr;
	t.localCount = 0;
}

void Vm::shutdown() {
	events.indexed = false;
	stopAllThreads(false);
	m_restarts = {};
	if (m_file) {
		fclose(m_file);
		m_file = nullptr;
	}
	if (m_imgFile) {
		fclose(m_imgFile);
		m_imgFile = nullptr;
	}
	for (StreamSlot& s : m_streamSlots) {
		if (s.data) {
			if (s.fromHost && m_host) m_host->freeBytes(s.data);
			else free(s.data);
		}
		s = { -1, false, 0, nullptr, false };
	}
	m_imgCount = 0;
	if (m_globals) {
		if (m_globalsFromHost && m_host) m_host->freeBytes(m_globals);
		else free(m_globals);
		m_globals = nullptr;
		m_globalsFromHost = false;
	}
	if (m_pageMem) {
		if (m_pagesFromHost && m_host) m_host->freeBytes(m_pageMem);
		else free(m_pageMem);
		m_pageMem = nullptr;
		m_pagesFromHost = false;
	}
	m_memBuf = nullptr;
	m_memSize = 0;
#ifndef ARM9
	m_embedded = {};
	m_inEvent = m_inMissionThread = false;
#endif
	m_globalBytes = 0;
	m_ready = false;
	m_hdr = {};
	m_stats = {};
	m_pageClock = 0;
	m_missionFlagOff = 0;
	m_hasMissionFlag = false;
	m_missionRunning = false;
	memset(m_pages, 0, sizeof m_pages);
	memset(m_missionOffsets, 0, sizeof m_missionOffsets);
	memset(m_imgDir, 0, sizeof m_imgDir);
	memset(m_threads, 0, sizeof m_threads);
}

bool Vm::ensureStorage() {
	if (m_globals && (m_memBuf || m_pageMem)) return true;
	const uint32_t gBytes = m_hdr.globalBytes ? m_hdr.globalBytes : m_globalBytes;
	if (!allocStorage(gBytes, m_file != nullptr)) return false;
	if (m_file && m_hdr.valid) {
		if (fseek(m_file, 0, SEEK_SET) == 0) {
			const size_t n = fread(m_globals, 1, m_globalBytes, m_file);
			if (n < m_globalBytes) memset(m_globals + n, 0, m_globalBytes - n);
		}
	} else if (m_memBuf && m_hdr.valid && m_hdr.globalBytes <= m_memSize) {
		memcpy(m_globals, m_memBuf, m_hdr.globalBytes);
	}
	return true;
}

bool Vm::readBytes(uint32_t off, void* dst, uint32_t len, int8_t streamSlot) {
	if (len == 0) return true;
#ifndef ARM9
	if (streamSlot == EventSlot) {
		if (!m_embedded.code || off > m_embedded.size || len > m_embedded.size-off) return false;
		memcpy(dst,m_embedded.code+off,len);
		return true;
	}
#endif
	if (streamSlot >= 0 && streamSlot < MAX_STREAM_SLOTS) {
		const StreamSlot& s = m_streamSlots[streamSlot];
		if (!s.data || off > s.size || len > s.size - off) return false;
		memcpy(dst, s.data + off, len);
		return true;
	}
	if (m_memBuf) {
		if (off > m_memSize || len > m_memSize - off) return false;
		memcpy(dst, m_memBuf + off, len);
		return true;
	}
	if (!m_file || off >= m_hdr.fileSize) return false;
	if (!m_pageMem) {
		return fseek(m_file, (long)off, SEEK_SET) == 0 && fread(dst, 1, len, m_file) == len;
	}
	uint8_t* out = (uint8_t*)dst;
	while (len > 0) {
		const uint32_t blk = off / PAGE_SIZE;
		const uint32_t inPage = off % PAGE_SIZE;
		uint32_t chunk = PAGE_SIZE - inPage;
		if (chunk > len) chunk = len;

		int hit = -1;
		for (int i = 0; i < PAGE_COUNT; i++) {
			if (m_pages[i].block == blk) { hit = i; break; }
		}
		if (hit >= 0) {
			m_stats.pageHits++;
			m_pages[hit].lastUse = ++m_pageClock;
		} else {
			m_stats.pageMisses++;
			int victim = 0;
			for (int i = 1; i < PAGE_COUNT; i++)
				if (m_pages[i].block == UINT32_MAX || m_pages[i].lastUse < m_pages[victim].lastUse) {
					victim = i;
					if (m_pages[i].block == UINT32_MAX) break;
				}
			const uint32_t fileOff = blk * PAGE_SIZE;
			if (fseek(m_file, (long)fileOff, SEEK_SET) != 0) return false;
			const size_t got = fread(m_pages[victim].data, 1, PAGE_SIZE, m_file);
			if (got == 0) return false;
			if (got < PAGE_SIZE) memset(m_pages[victim].data + got, 0, PAGE_SIZE - got);
			m_pages[victim].block = blk;
			m_pages[victim].lastUse = ++m_pageClock;
			hit = victim;
		}
		memcpy(out, m_pages[hit].data + inPage, chunk);
		out += chunk;
		off += chunk;
		len -= chunk;
	}
	return true;
}

bool Vm::parseHeader() {
	// GTA SA main.scm chunk chain (SCMChunks.hpp):
	// seg0 ('s'): global variable space -> goto seg1
	// seg1 (0):   used object names -> goto seg2
	// seg2 (1):   script file info + mission offset table -> goto seg3
	// seg3 (2):   streamed script definitions -> goto seg4
	// seg4 (3):   unknown/padding chunk -> goto seg5
	// seg5 (4):   extra info (globalVarSize, build) -> goto mainEntry
	uint8_t h[24];
	if (!readBytes(0, h, 8)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 's') return false;
	const uint32_t seg1 = le32(h + 3);
	if (seg1 < 8 || seg1 > m_hdr.fileSize) return false;

	if (!readBytes(seg1, h, 12)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 0) return false;
	const uint32_t seg2 = le32(h + 3);
	const uint32_t numUsedObj = le32(h + 8);
	if (seg2 < seg1 + 12 || seg2 > m_hdr.fileSize) return false;

	if (!readBytes(seg2, h, 24)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 1) return false;
	const uint32_t seg3 = le32(h + 3);
	const uint32_t mainSize = le32(h + 8);
	const uint32_t largestMission = le32(h + 12);
	const uint16_t numMissions = le16(h + 16);
	const uint16_t numExcl = le16(h + 18);
	m_hdr.missionLocals = le32(h + 20);
	if (seg3 < seg2 + 24 || seg3 > m_hdr.fileSize) return false;

	const uint16_t loadMissions = numMissions < MAX_MISSIONS ? numMissions : (uint16_t)MAX_MISSIONS;
	for (uint16_t i = 0; i < loadMissions; i++) {
		uint8_t b[4];
		if (!readBytes(seg2 + 24 + (uint32_t)i * 4, b, 4)) return false;
		m_missionOffsets[i] = le32(b);
	}

	if (!readBytes(seg3, h, 16)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 2) return false;
	const uint32_t seg4 = le32(h + 3);
	const uint32_t numStreamed = le32(h + 12);
	if (seg4 < seg3 + 16 || seg4 > m_hdr.fileSize) return false;

	if (!readBytes(seg4, h, 12)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 3) return false;
	const uint32_t seg5 = le32(h + 3);
	if (seg5 < seg4 + 8 || seg5 > m_hdr.fileSize) return false;

	if (!readBytes(seg5, h, 16)) return false;
	if (h[0] != 2 || h[1] != 0 || h[2] != 1 || h[7] != 4) return false;
	const uint32_t mainEntry = le32(h + 3);
	if (mainEntry < seg5 + 8 || mainEntry >= m_hdr.fileSize) return false;

	m_hdr.valid = true;
	m_hdr.globalBytes = seg1; // SA global var byte offsets index directly into ScriptSpace[0..seg1]
	m_hdr.seg1UsedObjects = seg1;
	m_hdr.numUsedObjects = numUsedObj;
	m_hdr.seg2Info = seg2;
	m_hdr.mainSize = mainSize;
	m_hdr.largestMission = largestMission;
	m_hdr.numMissions = numMissions;
	m_hdr.numExclusiveMissions = numExcl;
	m_hdr.seg3Streamed = seg3;
	m_hdr.numStreamed = numStreamed;
	m_hdr.mainEntry = mainEntry;
	return true;
}

bool Vm::openFile(const char* path) {
	shutdown();
	if (!path) return false;
	m_file = fopen(path, "rb");
	if (!m_file) return false;
	if (fseek(m_file, 0, SEEK_END) != 0) { shutdown(); return false; }
	const long sz = ftell(m_file);
	if (sz < 64) { shutdown(); return false; }
	m_hdr.fileSize = (uint32_t)sz;

	// Parse header directly from file; globals + page cache allocate lazily when a thread starts.
	if (!parseHeader()) { shutdown(); return false; }
	m_globalBytes = m_hdr.globalBytes;
	m_ready = true;
	return true;
}

bool Vm::openBuffer(const uint8_t* data, uint32_t size, uint32_t globalBytes, bool parseSaHeader) {
	shutdown();
	if (!data || size < 2) return false;
	m_memBuf = data;
	m_memSize = size;
	m_hdr.fileSize = size;
	if (parseSaHeader) {
		if (!parseHeader()) { shutdown(); return false; }
		if (!allocStorage(m_hdr.globalBytes, false)) { shutdown(); return false; }
		memcpy(m_globals, data, m_hdr.globalBytes < size ? m_hdr.globalBytes : size);
	} else {
		if (!allocStorage(globalBytes, false)) { shutdown(); return false; }
		m_hdr.valid = true;
		m_hdr.globalBytes = m_globalBytes;
		m_hdr.mainSize = size;
		m_hdr.mainEntry = 0;
	}
	m_ready = true;
	return true;
}

bool Vm::openScriptImg(const char* path) {
	// A live instruction pointer must never switch archives underneath it.
	for (const auto& t : m_threads) if (t.active && t.streamSlot>=0) return false;
	for (const auto& slot : m_streamSlots) if (slot.data) unloadStreamedScript(slot.scriptId);
	if (m_imgFile) { fclose(m_imgFile); m_imgFile = nullptr; }
	m_imgCount = 0;
	m_hdr.scriptImgEntries = 0;
	if (!path) return false;
	m_imgFile = fopen(path, "rb");
	if (!m_imgFile) return false;
	uint8_t h[8];
	if (fread(h, 1, 8, m_imgFile) != 8 || memcmp(h, "VER2", 4) != 0) {
		fclose(m_imgFile);
		m_imgFile = nullptr;
		return false;
	}
	const uint32_t n = le32(h + 4);
	const uint32_t keep = n < MAX_STREAMED_ENTRIES ? n : (uint32_t)MAX_STREAMED_ENTRIES;
	for (uint32_t i = 0; i < keep; i++) {
		uint8_t e[32];
		if (fread(e, 1, 32, m_imgFile) != 32) break;
		m_imgDir[i].offset = le32(e) * 2048u;
		m_imgDir[i].size = (uint32_t)le16(e + 4) * 2048u;
		memcpy(m_imgDir[i].name, e + 8, 24);
		m_imgDir[i].name[23] = '\0';
		m_imgCount++;
	}
	m_hdr.scriptImgEntries = m_imgCount;
	for (StreamSlot& s : m_streamSlots) s = { -1, false, 0, nullptr, false };
	return m_imgCount > 0;
}

int Vm::findStreamSlot(int id) const {
	for (int i = 0; i < MAX_STREAM_SLOTS; i++)
		if (m_streamSlots[i].scriptId == id && m_streamSlots[i].data) return i;
	return -1;
}

// The stock archive also holds AAA, an eight-byte data record. It has no
// script offset and cannot be entered as bytecode.
bool Vm::isStreamMetadata(int id) {
	uint8_t rec[28] = {};
	return id >= 0 && (uint32_t)id < m_hdr.numStreamed && m_hdr.seg3Streamed &&
	       readBytes(m_hdr.seg3Streamed + 16 + (uint32_t)id * 28, rec, sizeof rec, -1) &&
	       !memcmp(rec, "AAA", 4) && le32(rec + 20) == 0 && le32(rec + 24) == 8;
}

bool Vm::loadStreamedScript(int id) {
	if (!m_ready || !m_imgFile || id < 0) return false;
	const int loaded = findStreamSlot(id);
	if (loaded >= 0) {
		m_streamSlots[loaded].releasePending = false;
		return true;
	}
	// MAIN orders scripts by declaration, VER2 by filename. Only standalone
	// buffers without a declaration table use raw archive indices.
	int imgIdx = id;
	uint32_t bytes = 0;
	if (m_hdr.seg3Streamed) {
		uint8_t rec[28] = {};
		if ((uint32_t)id >= m_hdr.numStreamed ||
			!readBytes(m_hdr.seg3Streamed + 16 + (uint32_t)id * 28, rec, sizeof rec, -1))
			return false;
		bytes = le32(rec + 24);
		if (!bytes || !rec[0]) return false;
		rec[20] = 0;
		for (imgIdx = 0; imgIdx < m_imgCount; ++imgIdx) {
			char nm[24];
			memcpy(nm, m_imgDir[imgIdx].name, sizeof nm);
			char* ext = strchr(nm, '.');
			if (!ext || !eqNoCase(ext, ".scm")) continue;
			*ext = 0;
			if (eqNoCase(nm, (const char*)rec)) break;
		}
	}
	if (imgIdx >= m_imgCount) return false;
	const ImgEntry& ie = m_imgDir[imgIdx];
	if (!bytes) bytes = ie.size;
	if (!bytes || bytes > ie.size || bytes > 48 * 1024) return false;

	int slot = -1;
	for (int i = 0; i < MAX_STREAM_SLOTS; i++)
		if (!m_streamSlots[i].data) { slot = i; break; }
	if (slot < 0) {
		// Evict a slot with no active threads
		for (int i = 0; i < MAX_STREAM_SLOTS; i++) {
			bool inUse = false;
			for (const Thread& th : m_threads)
				if (th.active && th.streamSlot == i) { inUse = true; break; }
			if (!inUse) { slot = i; break; }
		}
	}
	if (slot < 0) return false;
	if (m_streamSlots[slot].data) {
		if (m_streamSlots[slot].fromHost && m_host) m_host->freeBytes(m_streamSlots[slot].data);
		else free(m_streamSlots[slot].data);
		m_streamSlots[slot] = { -1, false, 0, nullptr, false };
	}
	uint8_t* buf = (uint8_t*)(m_host ? m_host->allocBytes(bytes) : nullptr);
	const bool fromHost = buf != nullptr;
#ifndef ARM9
	if (!buf) buf = (uint8_t*)malloc(bytes);
#endif
	if (!buf) return false;
	if (fseek(m_imgFile, (long)ie.offset, SEEK_SET) != 0 || fread(buf, 1, bytes, m_imgFile) != bytes) {
		if (fromHost && m_host) m_host->freeBytes(buf); else free(buf);
		return false;
	}
	m_streamSlots[slot] = { (int16_t)id, false, bytes, buf, fromHost };
	return true;
}

bool Vm::isStreamedScriptLoaded(int id) const { return findStreamSlot(id) >= 0; }

static bool threadAvailable(const Thread& t, int i, const WorldEvents& events) {
	return !t.active && events.brainThread != i && events.pairThread != i;
}

int Vm::startStreamedScript(int id) {
	if (isStreamMetadata(id)) return -1;
	bool available = false;
	for (int i = 0; i < MAX_THREADS; ++i)
		if (threadAvailable(m_threads[i],i,events)) {
			available = true;
			break;
		}
	if (!available || (!isStreamedScriptLoaded(id) && !loadStreamedScript(id))) return -1;
	const int slot = findStreamSlot(id);
	if (slot < 0) return -1;
	return startThread(0, 0, "stream", false, (int8_t)slot);
}

void Vm::unloadStreamedScript(int id) {
	const int slot = findStreamSlot(id);
	if (slot < 0) return;
	for (const Thread& th : m_threads)
		if (th.active && th.streamSlot == slot) {
			m_streamSlots[slot].releasePending = true;
			return;
		}
	if (m_streamSlots[slot].fromHost && m_host) m_host->freeBytes(m_streamSlots[slot].data);
	else free(m_streamSlots[slot].data);
	m_streamSlots[slot] = { -1, false, 0, nullptr, false };
}

uint32_t Vm::missionOffset(uint16_t id) const {
	return id < m_hdr.numMissions && id < MAX_MISSIONS ? m_missionOffsets[id] : 0;
}

// Native free roam bypasses MAIN and INITIAL. Decode only constant declarations
// in the stock script. A different layout must still work through normal SCM.
bool Vm::indexEventBatch(int batch, uint8_t* buf, size_t size) {
	if (batch == 0) { events.indexed = false; events.reset(); }
	if (!m_ready || !buf || size < 2048 || batch < 0 || batch > 10) return false;
	auto number = [](const uint8_t* p) { float f; memcpy(&f,p,4); return f; };
	if (!batch) {
		if (!readBytes(58527,buf,867)) return false;
		const uint8_t* p = buf;
		for (int i = 0; i < 35; ++i, p+=15) {
			if (i == 20) p += 7; // intervening global assignment
			if (le16(p)!=0x929 || p[2]!=4 || p[4]!=4 || p[6]!=4 || p[8]!=6 || p[13]!=4) return false;
			events.allocate(p[3],(int8_t)p[5],p[7],true,number(p+9),(int8_t)p[14]);
		}
		p += 7;
		for (int i = 0; i < 22; ++i, p+=13) {
			if (le16(p)!=(i ? 0x884 : 0x7d3) || p[2]!=4 || p[4]!=9) return false;
			char key[9]{};
			memcpy(key,p+5,8);
			events.registerName(p[3],key,i!=0);
		}
		for (int i = 0; i < 5; ++i) {
			const int len = i < 3 ? 8 : 9;
			if (le16(p)!=0x928 || p[2]!=4 || p[4]!=(len==8 ? 4 : 5) || p[len-2]!=4) return false;
			events.allocate(p[3],len==8 ? p[5] : le16(p+5),p[len-1],false,25,-1);
			p += len;
		}
		return events.brainCount == 40 && events.nameCount == 22;
	}
	const bool stunt = batch <= 3;
	const int stride = stunt ? 80 : 64;
	const int per = stunt ? 25 : 32;
	const int first = per*(batch-(stunt ? 1 : 4));
	const int left = (stunt ? 70 : 209)-first;
	const int count = left > per ? per : left;
	if (!readBytes((stunt ? 206815 : 220755)+first*stride,buf,count*stride)) return false;
	for (int i = 0; i < count; ++i) {
		const auto* p = buf+i*stride;
		if (le16(p)!=(stunt ? 0x814 : 0x4f8) || (stunt ? p[77]!=5 : p[2]!=4)) return false;
		float coords[15];
		for (int j = 0; j < (stunt ? 15 : 12); ++j) {
			const auto* v = p+(stunt ? 2 : 4)+5*j;
			if (*v != 6) return false;
			coords[j] = number(v+1);
		}
		if (!events.add(stunt,stunt ? le16(p+78) : p[3],coords)) return false;
	}
	if (batch == 10) {
		events.indexed = events.pieceCount == 209 && events.jumpCount == 70 &&
		                 events.brainCount == 40 && events.nameCount == 22;
		return events.indexed;
	}
	return true;
}

// The native story skips INITIAL. Read just the two fixed stock data blocks,
// verifying each opcode, operand type and global reference before use.
bool Vm::indexPickups(uint8_t* buf, size_t size) {
	if (!m_ready || !m_host || !buf || size < 3500) return false;
	auto& pool = m_host->pickups;
	// Reject incomplete or modified tables as a unit.
	struct Rollback {
		Pickups& pool;
		~Rollback() { if (!pool.indexed) pool.reset(); }
	} rollback{pool};
	pool.indexed = false;
	pool.reset();
	auto number = [](const uint8_t* p) { float f; memcpy(&f, p, sizeof f); return f; };
	auto valid = [](const Pickups::Point& p) {
		return fabsf(p.x) <= 4000 && fabsf(p.y) <= 4000 && fabsf(p.z) <= 2000;
	};
	if (!readBytes(240465, buf, 3000)) return false;
	for (int i = 0; i < 150; ++i) {
		const auto* p = buf + 20*i;
		const int set = i / 50;
		const int op = set == 0 ? 0x0959 : set == 1 ? 0x0958 : 0x095A;
		if (le16(p) != op || p[2] != 6 || p[7] != 6 || p[12] != 6 ||
		    p[17] != 2 || le16(p+18) != 0x2d08 + 4*i) return false;
		auto& point = pool.points[i];
		point = {number(p+3), number(p+8), number(p+13), (Pickups::Kind)(Pickups::Horseshoe+set), false, false, 0};
		if (!valid(point)) return false;
	}
	if (!readBytes(194924, buf, 3500)) return false;
	int cursor = 0;
	for (int i = 0; i < 32; ++i) {
		const int x = 0x17d0 + 4*i;
		int pos = -1, marker = -1, price = 0;
		for (int j = cursor; j <= 3500-30; ++j) {
			const auto* p = buf+j;
			if (p[2] != 2) continue;
			if (le16(p) == 4 && le16(p+3) == x+0x204)
				price = p[5] == 5 ? le16(p+6) : p[5] == 1 ? (int)le32(p+6) : 0;
			if (le16(p+3) != x) continue;
			if (le16(p) == 5 && p[5] == 6) pos = j;
			if (le16(p) == 0x517 || le16(p) == 0x518) { marker = j; break; }
		}
		if (pos < 0 || marker < pos + 30) return false;
		const auto* p = buf+pos;
		const auto* m = buf+marker;
		for (int k = 0; k < 3; ++k) {
			const auto* a = p+10*k;
			if (le16(a) != 5 || a[2] != 2 || le16(a+3) != x+128*k || a[5] != 6 ||
			    m[2+3*k] != 2 || le16(m+3+3*k) != x+128*k) return false;
		}
		const bool sale = le16(m) == 0x518;
		if (sale && (m[11] != 2 || le16(m+12) != x+0x204 || price <= 0)) return false;
		const auto* key = m + (sale ? 14 : 11);
		if (*key != 9 || memcmp(key+1, sale ? "PROP_3" : "PROP_4", 6)) return false;
		auto& point = pool.points[150+i];
		point = {number(p+6),number(p+16),number(p+26),sale ? Pickups::Sale : Pickups::Locked,false,false,0};
		if (!valid(point)) return false;
		pool.prices[i] = sale ? price : 0;
		if (i >= 2) cursor = marker + 1; // First three positions precede all markers.
	}
	pool.indexed = true;
	return true;
}

bool Vm::usedObjectName(int32_t negModelId, char out[25]) {
	if (!m_ready || negModelId >= 0) return false;
	const uint32_t idx = 0u - (uint32_t)negModelId;
	if (idx == 0 || idx >= m_hdr.numUsedObjects) return false;
	if (!readBytes(m_hdr.seg1UsedObjects + 12 + idx * 24, out, 24)) return false;
	out[24] = '\0';
	return true;
}

// --- Stream Readers ---------------------------------------------------------

uint8_t Vm::readU8(Thread& t) {
	uint8_t v = 0;
	if (!readBytes(t.ip, &v, 1, t.codeSlot())) { t.faulted = true; return 0; }
	t.ip += 1;
	return v;
}

int8_t Vm::readS8(Thread& t) { return (int8_t)readU8(t); }

uint16_t Vm::readU16(Thread& t) {
	uint8_t b[2] = {};
	if (!readBytes(t.ip, b, 2, t.codeSlot())) { t.faulted = true; return 0; }
	t.ip += 2;
	return le16(b);
}

int16_t Vm::readS16(Thread& t) { return (int16_t)readU16(t); }

uint32_t Vm::readU32(Thread& t) {
	uint8_t b[4] = {};
	if (!readBytes(t.ip, b, 4, t.codeSlot())) { t.faulted = true; return 0; }
	t.ip += 4;
	return le32(b);
}

int32_t Vm::readS32(Thread& t) { return (int32_t)readU32(t); }

float Vm::readF32(Thread& t) {
	const uint32_t bits = readU32(t);
	float f = 0.0f;
	memcpy(&f, &bits, 4);
	return f;
}

// --- Variables, Arrays & Parameters -----------------------------------------

uint8_t* Vm::globalPtr(uint32_t byteOffset, uint32_t accessBytes) {
	if (!m_globals || byteOffset > m_globalBytes || accessBytes > m_globalBytes - byteOffset)
		return nullptr;
	return m_globals + byteOffset;
}

int32_t Vm::globalInt(uint32_t byteOffset) const {
	if (!m_globals || byteOffset + 4 > m_globalBytes) return 0;
	int32_t v = 0;
	memcpy(&v, m_globals + byteOffset, 4);
	return v;
}

void Vm::setGlobalInt(uint32_t byteOffset, int32_t value) {
	if (!m_globals || byteOffset + 4 > m_globalBytes) return;
	memcpy(m_globals + byteOffset, &value, 4);
}

float Vm::globalFloat(uint32_t byteOffset) const {
	if (!m_globals || byteOffset + 4 > m_globalBytes) return 0.0f;
	float v = 0.0f;
	memcpy(&v, m_globals + byteOffset, 4);
	return v;
}

void Vm::setGlobalFloat(uint32_t byteOffset, float value) {
	if (!m_globals || byteOffset + 4 > m_globalBytes) return;
	memcpy(m_globals + byteOffset, &value, 4);
}

void Vm::readArrayInfo(Thread& t, bool advanceIp, uint16_t& base, int32_t& idx) {
	const uint32_t savedIp = t.ip;
	base = readU16(t);
	const uint16_t idxVar = readU16(t);
	const uint8_t size = readU8(t);
	const uint8_t flags = readU8(t);
	(void)size;
	const bool idxIsGlobal = (flags & 0x80u) != 0;
	if (idxIsGlobal) {
		idx = globalInt(idxVar);
	} else {
		idx = idxVar < t.localCount ? t.locals[idxVar].i : 0;
	}
	if (idx < 0) idx = 0;
	if (!advanceIp) t.ip = savedIp;
}

// Private scratch words avoid allocating or overwriting MAIN's globals.
// Outdoor scripts use locals 0..9 followed by the mapped scalars below.
Param* Vm::mapGlobal(Thread& t, uint16_t off) {
	#ifndef ARM9
	if (t.mapScript==Thread::Embedded) {
		if (!(off&3) && off/4u<m_embedded.count) return &m_embedded.words[off/4];
		t.faulted=true;
		return nullptr;
	}
#endif
	if (t.mapScript==Thread::Gym) return gymGlobal(t,off);
	if (t.mapScript==Thread::Barber) {
		// BARB setup uses no local variables. Keep its camera and position
		// block after timer B, with room for both eight-byte shop labels.
		if (off>=38916 && off<=39220 && !(off&3))
			return &t.locals[MAX_LOCAL_VARS+MAX_TIMERS+(off-38916)/4];
		static constexpr uint16_t words[]={8,616,2712,2716,2720,2824,2828,9660,9668,9672,9676,9680,10176,10180,11004};
		for (unsigned i=0;i<sizeof words/sizeof *words;++i)
			if (words[i]==off) return &t.locals[i];
		t.faulted=true;
		return nullptr;
	}
	// Both instances of GATEOS share the opening counter, never save it.
	if (off==2836 && t.mapScript==Thread::Gates && events.brainThread>=0)
		return &m_threads[events.brainThread].locals[30];
	static constexpr uint16_t offsets[] = {8,12,64,288,292,296,300,1664,13580,13584,
	                                       13604,13608,13612,13616,13620,13624,6084};
	for (unsigned i=0; i<sizeof offsets/sizeof *offsets; ++i)
		if (offsets[i]==off) return &t.locals[10+i];
	t.faulted=true;
	return nullptr;
}

Param* Vm::varPtr(Thread& t, uint32_t accessBytes) {
	const uint8_t type = readU8(t);
	switch (type) {
	case PARAM_GLOBAL_VAR:
	case PARAM_GLOBAL_SHORT_STR:
	case PARAM_GLOBAL_LONG_STR: {
		const uint16_t off = readU16(t);
		if (t.mapScript==Thread::Barber && accessBytes==8 && (off==2824 || off==38960)) return mapGlobal(t,off);
		if (t.mapScript) return accessBytes==4 ? mapGlobal(t,off) : nullptr;
		return (Param*)globalPtr(off, accessBytes);
	}
	case PARAM_LOCAL_VAR:
	case PARAM_LOCAL_SHORT_STR:
	case PARAM_LOCAL_LONG_STR: {
		const uint16_t idx = readU16(t);
		const uint32_t slots = (accessBytes + 3) / 4;
		if (idx + slots > t.localCount) return nullptr;
		return &t.locals[idx];
	}
	case PARAM_GLOBAL_ARR:
	case PARAM_GLOBAL_SHORT_STR_ARR:
	case PARAM_GLOBAL_LONG_STR_ARR: {
		uint16_t base = 0;
		int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		const uint32_t stride = type == PARAM_GLOBAL_LONG_STR_ARR ? 16u :
		                        type == PARAM_GLOBAL_SHORT_STR_ARR ? 8u : 4u;
		return (Param*)globalPtr(base + (uint32_t)idx * stride, accessBytes);
	}
	case PARAM_LOCAL_ARR:
	case PARAM_LOCAL_SHORT_STR_ARR:
	case PARAM_LOCAL_LONG_STR_ARR: {
		uint16_t base = 0;
		int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		const uint32_t strideSlots = type == PARAM_LOCAL_LONG_STR_ARR ? 4u :
		                             type == PARAM_LOCAL_SHORT_STR_ARR ? 2u : 1u;
		const uint32_t slot = base + (uint32_t)idx * strideSlots;
		const uint32_t need = (accessBytes + 3) / 4;
		if (slot >= t.localCount || need > t.localCount - slot) return nullptr;
		return &t.locals[slot];
	}
	default:
		t.faulted = true;
		return nullptr;
	}
}

void Vm::collectParams(Thread& t, int count) {
	for (int i = 0; i < count && i < MAX_PARAMS; i++) {
		const uint8_t type = readU8(t);
		m_params[i].i = 0;
		switch (type) {
		case PARAM_INT32:
			m_params[i].i = readS32(t);
			break;
		case PARAM_GLOBAL_VAR: {
			const uint16_t off = readU16(t);
			if (t.mapScript) {
				if (auto* value=mapGlobal(t,off)) m_params[i]=*value;
			} else m_params[i].i = globalInt(off);
			break;
		}
		case PARAM_LOCAL_VAR: {
			const uint16_t idx = readU16(t);
			if (idx < t.localCount) m_params[i] = t.locals[idx];
			break;
		}
		case PARAM_INT8:
			m_params[i].i = (int32_t)readS8(t);
			break;
		case PARAM_INT16:
			m_params[i].i = (int32_t)readS16(t);
			break;
		case PARAM_FLOAT:
			m_params[i].f = readF32(t);
			break;
		case PARAM_GLOBAL_ARR: {
			uint16_t base = 0; int32_t idx = 0;
			readArrayInfo(t, true, base, idx);
			m_params[i].i = globalInt(base + (uint32_t)idx * 4u);
			break;
		}
		case PARAM_LOCAL_ARR: {
			uint16_t base = 0; int32_t idx = 0;
			readArrayInfo(t, true, base, idx);
			const uint32_t slot = base + (uint32_t)idx;
			if (slot < t.localCount) m_params[i] = t.locals[slot];
			break;
		}
		default:
			t.faulted = true;
			return;
		}
	}
}

void Vm::storeParams(Thread& t, int count) {
	for (int i = 0; i < count && i < MAX_PARAMS; i++) {
		Param* dst = varPtr(t, 4);
		if (dst) {
			memcpy(dst, &m_params[i], 4);
		}
	}
}

void Vm::readTextLabel(Thread& t, char* out, uint16_t outCap) {
	if (!out || outCap == 0) return;
	memset(out, 0, outCap);
	const uint8_t type = readU8(t);
	switch (type) {
	case PARAM_SHORT_STR: {
		char tmp[8] = {};
		if (!readBytes(t.ip, tmp, 8, t.codeSlot())) { t.faulted = true; return; }
		t.ip += 8;
		const uint8_t n = outCap - 1 < 8 ? (uint8_t)(outCap - 1) : 8;
		memcpy(out, tmp, n);
		out[n] = '\0';
		break;
	}
	case PARAM_LONG_STR: {
		char tmp[16] = {};
		if (!readBytes(t.ip, tmp, 16, t.codeSlot())) { t.faulted = true; return; }
		t.ip += 16;
		const uint8_t n = outCap - 1 < 16 ? (uint8_t)(outCap - 1) : 16;
		memcpy(out, tmp, n);
		out[n] = '\0';
		break;
	}
	case PARAM_PASCAL_STR: {
		const uint8_t len = readU8(t);
		const uint8_t keep = len < outCap-1 ? len : uint8_t(outCap-1);
		if (keep && !readBytes(t.ip, out, keep, t.codeSlot())) { t.faulted = true; return; }
		t.ip += len;
		out[keep] = '\0';
		break;
	}
	case PARAM_GLOBAL_SHORT_STR:
	case PARAM_GLOBAL_LONG_STR: {
		const uint16_t off = readU16(t);
		const uint8_t maxLen = type == PARAM_GLOBAL_LONG_STR ? 16 : 8;
		const uint8_t* p = t.mapScript==Thread::Barber ?
		    (maxLen==8 && (off==2824 || off==38960) ? (const uint8_t*)mapGlobal(t,off) : nullptr) :
		    globalPtr(off, maxLen);
		if (p) {
			const uint8_t n = outCap - 1 < maxLen ? (uint8_t)(outCap - 1) : maxLen;
			memcpy(out, p, n);
			out[n] = '\0';
		}
		break;
	}
	case PARAM_LOCAL_SHORT_STR:
	case PARAM_LOCAL_LONG_STR: {
		const uint16_t idx = readU16(t);
		const uint8_t maxLen = type == PARAM_LOCAL_LONG_STR ? 16 : 8;
		const uint32_t slots = maxLen / 4;
		if (idx + slots <= t.localCount) {
			const uint8_t n = outCap - 1 < maxLen ? (uint8_t)(outCap - 1) : maxLen;
			memcpy(out, &t.locals[idx], n);
			out[n] = '\0';
		}
		break;
	}
	case PARAM_GLOBAL_SHORT_STR_ARR:
	case PARAM_GLOBAL_LONG_STR_ARR: {
		uint16_t base = 0; int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		const uint8_t maxLen = type == PARAM_GLOBAL_LONG_STR_ARR ? 16 : 8;
		const uint8_t* p = globalPtr(base + (uint32_t)idx * maxLen, maxLen);
		if (p) {
			const uint8_t n = outCap - 1 < maxLen ? (uint8_t)(outCap - 1) : maxLen;
			memcpy(out, p, n);
			out[n] = '\0';
		}
		break;
	}
	case PARAM_LOCAL_SHORT_STR_ARR:
	case PARAM_LOCAL_LONG_STR_ARR: {
		uint16_t base = 0; int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		const uint8_t maxLen = type == PARAM_LOCAL_LONG_STR_ARR ? 16 : 8;
		const uint32_t slot = base + (uint32_t)idx * (maxLen / 4);
		if (slot < t.localCount && (maxLen / 4u) <= t.localCount - slot) {
			const uint8_t n = outCap - 1 < maxLen ? (uint8_t)(outCap - 1) : maxLen;
			memcpy(out, &t.locals[slot], n);
			out[n] = '\0';
		}
		break;
	}
	default:
		t.faulted = true;
		break;
	}
}

void Vm::readNewThreadParams(Thread& src, Thread& dst) {
	int i = 0;
	for (;;) {
		const uint8_t type = readU8(src);
		if (src.faulted || type == PARAM_END) break;
		Param val{};
		switch (type) {
		case PARAM_INT32: val.i = readS32(src); break;
		case PARAM_GLOBAL_VAR: val.i = globalInt(readU16(src)); break;
		case PARAM_LOCAL_VAR: {
			const uint16_t idx = readU16(src);
			if (idx < src.localCount) val = src.locals[idx];
			break;
		}
		case PARAM_INT8: val.i = (int32_t)readS8(src); break;
		case PARAM_INT16: val.i = (int32_t)readS16(src); break;
		case PARAM_FLOAT: val.f = readF32(src); break;
		case PARAM_GLOBAL_ARR: {
			uint16_t base = 0; int32_t idx = 0;
			readArrayInfo(src, true, base, idx);
			val.i = globalInt(base + (uint32_t)idx * 4u);
			break;
		}
		case PARAM_LOCAL_ARR: {
			uint16_t base = 0; int32_t idx = 0;
			readArrayInfo(src, true, base, idx);
			if (base + (uint32_t)idx < src.localCount) val = src.locals[base + idx];
			break;
		}
		default:
			src.faulted = true;
			return;
		}
		if (i < MAX_LOCAL_VARS) dst.inlineLocals[i++] = val;
	}
}

bool Vm::skipOneParam(Thread& t, bool zeroIfVar) {
	const uint8_t type = readU8(t);
	if (t.faulted) return false;
	switch (type) {
	case PARAM_INT8: (void)readU8(t); return !t.faulted;
	case PARAM_INT16: (void)readU16(t); return !t.faulted;
	case PARAM_INT32:
	case PARAM_FLOAT: (void)readU32(t); return !t.faulted;
	case PARAM_GLOBAL_VAR: {
		const uint16_t off = readU16(t);
		if (zeroIfVar) setGlobalInt(off, 0);
		return !t.faulted;
	}
	case PARAM_LOCAL_VAR: {
		const uint16_t idx = readU16(t);
		if (zeroIfVar && idx < t.localCount) t.locals[idx].i = 0;
		return !t.faulted;
	}
	case PARAM_GLOBAL_ARR: {
		uint16_t base = 0; int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		if (zeroIfVar) setGlobalInt(base + (uint32_t)idx * 4u, 0);
		return !t.faulted;
	}
	case PARAM_LOCAL_ARR: {
		uint16_t base = 0; int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		if (zeroIfVar && base + (uint32_t)idx < t.localCount) t.locals[base + idx].i = 0;
		return !t.faulted;
	}
	case PARAM_SHORT_STR: t.ip += 8; return true;
	case PARAM_LONG_STR: t.ip += 16; return true;
	case PARAM_PASCAL_STR: { const uint8_t len = readU8(t); t.ip += len; return !t.faulted; }
	case PARAM_GLOBAL_SHORT_STR:
	case PARAM_LOCAL_SHORT_STR:
	case PARAM_GLOBAL_LONG_STR:
	case PARAM_LOCAL_LONG_STR: (void)readU16(t); return !t.faulted;
	case PARAM_GLOBAL_SHORT_STR_ARR:
	case PARAM_LOCAL_SHORT_STR_ARR:
	case PARAM_GLOBAL_LONG_STR_ARR:
	case PARAM_LOCAL_LONG_STR_ARR: {
		uint16_t base = 0; int32_t idx = 0;
		readArrayInfo(t, true, base, idx);
		return !t.faulted;
	}
	default:
		t.faulted = true;
		return false;
	}
}

// --- Thread Lifecycle -------------------------------------------------------

#ifndef ARM9
int Vm::startEvent(uint32_t ip,const char* name) {
	if (!m_ready || !m_file || !m_embedded.code || !m_embedded.words ||
	    ip>=m_embedded.size || !ensureStorage()) return -1;
	const int id=allocateThread(ip,ip,name,false,EventSlot);
	if (id>=0) m_threads[id].mapScript=Thread::Embedded;
	return id;
}
#endif

int Vm::startThread(uint32_t entryIp, uint32_t baseIp, const char* name, bool isMission, int8_t streamSlot) {
	const uint32_t limit = (streamSlot >= 0 && streamSlot < MAX_STREAM_SLOTS)
	                       ? m_streamSlots[streamSlot].size : m_hdr.fileSize;
	if (!m_ready || entryIp >= limit || !ensureStorage()) return -1;
	return allocateThread(entryIp,baseIp,name,isMission,streamSlot);
}

int Vm::allocateThread(uint32_t entryIp, uint32_t baseIp, const char* name, bool isMission, int8_t streamSlot, unsigned extraWords) {
	// CRunningScript uses a larger local space for the current mission.
	// INTRO2 already addresses slot 92 during its opening sequence.
	uint32_t count = MAX_LOCAL_VARS + MAX_TIMERS + extraWords;
	if (isMission) {
		count = m_hdr.missionLocals ? m_hdr.missionLocals : MAX_MISSION_LOCALS;
		if (count < MAX_LOCAL_VARS + MAX_TIMERS) count = MAX_LOCAL_VARS + MAX_TIMERS;
		if (count > MAX_MISSION_LOCALS) return -1;
	}
	for (int i = 0; i < MAX_THREADS; i++) {
		if (threadAvailable(m_threads[i],i,events)) {
			Thread& t = m_threads[i];
			if (m_minigame == &t) m_minigame = nullptr;
			releaseLocals(t);
			t = {};
			t.localCount = count;
			t.locals = t.inlineLocals;
			if (isMission || extraWords) {
				// MAIN can launch INITIAL and INITIL2 in the same tick.
				const size_t bytes = count * sizeof(Param);
				t.locals = m_host ? (Param*)m_host->allocBytes(bytes) : nullptr;
				t.localsFromHost = t.locals != nullptr;
#ifndef ARM9
				if (!t.locals) t.locals = (Param*)malloc(bytes);
#endif
				if (!t.locals) { t.localCount = 0; return -1; }
				memset(t.locals, 0, bytes);
				if (isMission) m_missionRunning = true;
			}
			copyLowerName(t.name, name ? name : "noname");
			t.baseIp = baseIp;
			t.ip = entryIp;
			t.streamSlot = streamSlot;
			t.active = true;
			t.isMission = isMission;
			t.usesCleanup = isMission;
			t.deathArrestCheck = true;
			return i;
		}
	}
	return -1;
}

int Vm::startMission(uint16_t missionId) {
	const uint32_t off = missionOffset(missionId);
	if (!off || off >= m_hdr.fileSize) return -1;
	leaveServices();
	finishBrain();
	advanceParking(false);
	return startThread(off, off, "mission", true);
}

bool Vm::decisionReaction(int handle, Reaction& out, bool group) const {
	// Built-in DecisionMakerCharTemplate values (Gang through Indoors).
	if (handle >= 65536 && handle <= 65543) {
		static constexpr Reaction templates[] = {
			Reaction::Tough, Reaction::Tough, Reaction::Normal, Reaction::Tough,
			Reaction::Weak, Reaction::Normal, Reaction::Passive, Reaction::Normal
		};
		out = templates[handle - 65536];
		return true;
	}
	for (const auto& d : m_decisions) {
		if (handle && d.handle == handle && d.group == group) { out = d.reaction; return true; }
	}
	return false;
}

// CDecisionMakerTypes::MakeDecision. Use the caller's random stream so an
// ambient event cannot change the sequence of SCM random-number commands.
int Vm::eventTask(int decision, int event, int relation, bool inCar, uint32_t roll) const {
	if (decision <= 0 || decision > 65535 || (unsigned)relation >= 4) return -1;
	int total = 0;
	bool custom = false;
	for (const auto& r : m_responses) {
		if (r.handle != decision || r.event != event) continue;
		custom = true;
		if (r.modes & (inCar ? 1 : 2)) total += r.weights[relation];
	}
	if (!total) {
		if (custom) return 200;
		for (const auto& d:m_decisions)
			if (d.handle==decision && d.suppresses(event)) return 200;
		return -1;
	}
	int choice = roll % total;
	for (const auto& r : m_responses) {
		if (r.handle != decision || r.event != event || !(r.modes & (inCar ? 1 : 2))) continue;
		choice -= r.weights[relation];
		if (choice < 0) return r.task;
	}
	return 200;
}

// CDecisionMakerTypesFileLoader installs the eight shared ped profiles
// before the mission-specific files. Preserve that identity across copies.
int Vm::decisionProfile(int handle) const {
	if (handle>=65536 && handle<=65543) return handle-65536;
	for (const auto& d:m_decisions) if (handle && d.handle==handle) return d.profile;
	return -1;
}

int Vm::pedEventTask(int decision, Reaction profile, int event, int relation, bool inCar, uint32_t roll) const {
	if (!decision || (unsigned)relation>=4) return -1;
	const int custom=eventTask(decision,event,relation,inCar,roll);
	if (custom>=0) return custom;
	const int id=decisionProfile(decision);
	if (id<0) return profile==Reaction::Passive ? 200 : -1;
	struct DecisionRow { uint16_t task; uint8_t event, modes; uint16_t weight[4]; };
#include "game/scm_decisions.inc"
	const unsigned mode=inCar ? 1 : 2;
	int total=0;
	for (int i=offsets[id];i<offsets[id+1];++i) {
		const auto& r=rows[i];
		if (r.event==event && (r.modes&mode)) total+=r.weight[relation];
	}
	if (!total) return id==6 ? 200 : -1;
	int choice=roll%total;
	for (int i=offsets[id];i<offsets[id+1];++i) {
		const auto& r=rows[i];
		if (r.event==event && (r.modes&mode) && (choice-=r.weight[relation])<0) return r.task;
	}
	return 200;
}

bool Vm::copyResponses(int src, int dst) {
	int available = 0, needed = 0;
	for (const auto& r : m_responses) {
		if (!r.handle) ++available;
		else if (r.handle == src) ++needed;
	}
	if (needed > available) return false;
	for (const auto& r : m_responses) {
		if (r.handle != src) continue;
		for (auto& slot : m_responses) {
			if (slot.handle) continue;
			slot = r;
			slot.handle = dst;
			break;
		}
	}
	return true;
}

// CTaskComplexSequence. Scripts can clear the handle immediately after
// assigning the same immutable sequence to several independent actors.
Vm::Sequence* Vm::sequence(int handle) {
	if (handle > 0)
		for (auto* s : m_sequences) if (s && s->handle == handle) return s;
	return nullptr;
}

void Vm::clearSequence(Sequence* s) {
	if (!s) return;
	s->handle = 0;
	if (s->parents) return;
	for (const auto& r : m_runs) if (r.depth && r.stack[0].seq == s) return;
	for (int i = 0; i < s->count; ++i) {
		if (s->tasks[i].routed()) releaseRoute(s->tasks[i].route.path);
		if (!s->tasks[i].nested()) continue;
		auto* child = s->tasks[i].child.seq;
		if (!--child->parents && !child->handle) clearSequence(child);
	}
	for (auto& slot : m_sequences) {
		if (slot != s) continue;
		slot = nullptr;
		if (s->fromHost) m_host->freeBytes(s);
		else free(s);
		return;
	}
}

Vm::Look* Vm::lookFor(int actor) {
	for (auto& g : m_looks) if (g.op && g.actor == actor) return &g;
	return nullptr;
}

void Vm::clearLook(int actor) {
	if (auto* g = lookFor(actor)) {
		*g = {};
		if (m_host) m_host->lookDirection(actor, 0, 0, 0);
	}
}

// CTaskComplexLookAtEntity. Keep the secondary task independent of locomotion.
void Vm::updateLook(Look& g, uint32_t dt) {
	float x, y, z, targetZ=0;
	if (!m_host || (g.ms >= 0 && dt >= (uint32_t)g.ms) || m_host->isCharDead(g.actor) ||
	    !m_host->getCharPos(g.actor, x, y, z) ||
	    (g.kind == Parent::Char && (!world::shareArea(m_host->charArea(g.actor),m_host->charArea(g.target)) ||
	     !m_host->getCharPos(g.target, g.x, g.y, targetZ))) ||
	    (g.kind == Parent::Car && !m_host->getCarPos(g.target, g.x, g.y, z)) ||
	    (g.kind == Parent::Object && !m_host->getObjectPos(g.target, g.x, g.y, z))) {
		clearLook(g.actor);
		return;
	}
	if (g.ms >= 0) g.ms -= dt;
	float dz=0;
	if (g.kind == Parent::Char) {
		auto eyeHeight=[&](int actor) {
			if (m_host->prone(actor) || m_host->isCharDead(actor)) return .25f;
			return m_host->charInAnyCar(actor) ? .65f : 1.6f;
		};
		dz=(targetZ-z)+(eyeHeight(g.target)-eyeHeight(g.actor));
	}
	m_host->lookDirection(g.actor, g.x - x, g.y - y, dz);
}

void Vm::releaseRoute(Route* path) {
	if (!path || --path->refs) return;
	if (path->fromHost) m_host->freeBytes(path);
	else free(path);
}

void Vm::flushRoute(Thread& t,bool patrol) {
	auto*& path = routeBuilder(t,patrol);
	releaseRoute(path);
	path = nullptr;
}

void Vm::extendRoute(Thread& t,const RoutePoint& point,const PatrolClip* clip) {
	// CPointRoute contains positions only. Keep animation labels off the
	// common path, including copies held by active tasks and sequences.
	auto*& path=routeBuilder(t,clip != nullptr);
	if (path && path->count>=Route::Capacity) return;
	if (!path || path->refs>1) {
		const auto size=clip ? sizeof(PatrolRoute) : sizeof(Route);
		void* data=m_host ? m_host->allocBytes(size) : nullptr;
		const bool managed=data!=nullptr;
#ifndef ARM9
		if (!data) data=malloc(size);
#endif
		if (!data) return;
		Route* copy;
		if (clip) {
			auto* patrol=new (data) PatrolRoute{};
			if (path) *patrol=*static_cast<const PatrolRoute*>(path);
			copy=patrol;
		} else {
			copy=new (data) Route{};
			if (path) *copy=*path;
		}
		copy->fromHost=managed;
		copy->refs=1;
		releaseRoute(path);
		path=copy;
	}
	if (clip) static_cast<PatrolRoute*>(path)->clips[path->count]=*clip;
	path->points[path->count++]=point;
}

Vm::Follower* Vm::follower(int actor) {
	for (auto& r:m_followers) if (r.op && r.actor==actor) return &r;
	return nullptr;
}

void Vm::stopRoute(Follower& r) {
	if (m_host && (m_host->walkActive(r.actor,r.task.car ? 0x05D1 : r.op) ||
	    (r.animating && m_host->animationCommand(r.actor,0x062E,nullptr,r.op)==1)))
		m_host->taskClear(r.actor);
	releaseRoute(r.task.path);
	r={};
}

void Vm::routeLeg(Follower& r) {
	const auto& p=r.task.path->points[r.index];
	if (r.op==0x07E7)
		m_host->driveTo(r.actor,r.task.car,p.x,p.y,p.z,r.task.speed,r.task.driveMode,r.task.model,r.task.style);
	else if (r.task.car) m_host->taskDrive(r.actor,r.task.car,p.x,p.y,p.z,r.task.speed);
	else m_host->taskWalk(r.actor,p.x,p.y,p.z,r.task.move,r.op,-1);
}

void Vm::advanceRoutes() {
	for (auto& r:m_followers) {
		if (!r.op) continue;
		const int car=r.task.car;
		if (!m_host || !m_host->doesCharExist(r.actor) || m_host->isCharDead(r.actor) ||
		    (car && m_host->isCarDead(car))) { stopRoute(r); continue; }
		if (r.animating) {
			if (m_host->animationCommand(r.actor,0x062E,nullptr,r.op)==1) continue;
			r.animating=false;
		} else {
			if (m_host->walkActive(r.actor,car ? 0x05D1 : r.op)) continue;
			// A failed boarding or blocked trip must not silently skip waypoints.
			const auto& p=r.task.path->points[r.index];
			float x,y,z;
			const bool located=car ? m_host->driverOf(car)==r.actor && m_host->getCarPos(car,x,y,z)
			                       : m_host->getCharPos(r.actor,x,y,z);
			// Do not advance a car route under a bridge or on another deck.
			if (!located || (car && p.z>-100.f && fabsf(z-p.z)>4.f) || m_host->walkingToGoal(r.actor) ||
			    (x-p.x)*(x-p.x)+(y-p.y)*(y-p.y)>(car ? 16.f : 2.25f)) {
				stopRoute(r);
				continue;
			}
			const auto* labels = r.op==0x0817 ?
			    &static_cast<const PatrolRoute*>(r.task.path)->clips[r.index] : nullptr;
			if (labels && labels->anim[0] && !eqNoCase(labels->anim,"NULL")) {
				Animation clip{"","",r.op,-1,8,false,true,true,false,false,false};
				strcpy(clip.name,labels->anim);
				strcpy(clip.block,labels->block);
				m_host->playAnimation(r.actor,clip);
				r.animating=true;
				continue;
			}
		}
		const int count=r.task.path->count;
		// One-way, return once, ping-pong or loop. One transition per tick.
		if (r.reverse && r.index) --r.index;
		else if (!r.reverse && r.index+1<count) ++r.index;
		else if (count>1 && r.task.mode==3) r.index=0;
		else if (count>1 && (r.task.mode==2 || (r.task.mode==1 && !r.reverse))) {
			r.reverse=!r.reverse;
			r.index=r.reverse ? count-2 : 1;
		} else { stopRoute(r); continue; }
		routeLeg(r);
	}
}

bool Host::spots(int actor,int subject,bool front) {
	float p[3];
	if (actor==subject || !actorVisible(actor) || !actorVisible(subject) || !world::shareArea(charArea(actor),charArea(subject)) ||
	    !world::visibleInArea(charArea(subject),objectArea()) || !getCharPos(subject,p[0],p[1],p[2])) return false;
	p[2]+=prone(subject) || isCharDead(subject) ? .25f : charInAnyCar(subject) ? .65f : ducking(subject) ? .8f : 1.2f;
	return sees(actor,p,front,subject);
}

bool Host::sees(int actor,const float* target,bool front,int subject) {
	float eye[3];
	if (!actorVisible(actor) || isCharDead(actor) || !world::visibleInArea(charArea(actor),objectArea()) ||
	    !getCharPos(actor,eye[0],eye[1],eye[2])) return false;
	eye[2]+=prone(actor) ? .3f : charInAnyCar(actor) ? .7f : ducking(actor) ? .95f : 1.5f;
	const float x=target[0]-eye[0], y=target[1]-eye[1], z=target[2]-eye[2], range=sightRange(actor);
	if (!(range>0 && x*x+y*y+z*z<=range*range)) return false;
	if (front) {
		const float angle=getCharHeading(actor)*DEG_TO_RAD;
		if (!Sight::inFront(cosf(angle)*y-sinf(angle)*x,x*x+y*y)) return false;
	}
	return clearActorSight(actor,subject,eye,target);
}

bool Host::onScreen(bool object,int h,bool photo) {
	float p[3], radius=1;
	if (object) {
		auto* o=objects.get(h);
		if (!o || !o->visible || !o->health || (o->area!=13 && o->area!=objectArea())) return false;
		float box[]={-.5f,-.5f,-.5f,.5f,.5f,.5f};
		objectBounds(*o,box);
		float sum=0;
		for (int i=0;i<3;++i) {
			p[i]=o->pos[i];
			for (int j=0;j<3;++j) p[i]+=o->basis[j][i]*(box[j]+box[j+3])*.5f*o->scale;
			const float width=box[i+3]-box[i];
			sum+=width*width;
		}
		radius=.5f*fabsf(o->scale)*sqrtf(sum);
	} else {
		if (!actorVisible(h) || !world::visibleInArea(charArea(h),objectArea()) || !getCharPos(h,p[0],p[1],p[2])) return false;
		p[2]+=isCharDead(h) ? .25f : .9f;
	}
	// Aim at the centre. Exclude the photographed object's own collision.
	return sight.contains(p,photo ? 0 : radius) &&
	       (!photo || clearSight(sight.eye,p,Sight::Buildings|(object ? 0 : Sight::Objects)));
}

void Vm::takePhoto() {
	if (!m_host) return;
	auto mark=[&](bool object,int h) {
		if (m_host->onScreen(object,h,true)) m_photos|=photoBit(object,h);
	};
	mark(false,1);
	for (int i=0;i<DamageHistory::Peds;++i) mark(false,100+i);
	for (int i=1;i<=ObjectPool::Capacity;++i) mark(true,i);
}

void Vm::resetSequences() {
	releaseVisitor();
	m_visitDeadline=0;
	m_photos=0;
	userMarkers.clear();
	m_visibility.resetEffects();
	for (auto& r:m_followers) if (r.op) stopRoute(r);
	for (auto& path:m_routes) { releaseRoute(path); path=nullptr; }
	for (auto& p : m_pendingAnim) p = {};
	for (auto& s:m_social) if (s.op) cancelSocial(s.actor);
	for (auto& w : m_objectWalks) if (w.op) stopObjectWalk(w);
	for (auto& a : m_spots) if (a.used) clearSpot(a);
	if (m_host) m_host->releaseMounts();
	for (auto& g : m_looks) if (g.op) clearLook(g.actor);
	for (auto& r : m_runs) r = {};
	for (auto& task : m_direct) task = {};
	for (auto& t : m_threads) { t.recording = 0; t.nextMove = 0; }
	for (auto* s : m_sequences) if (s) clearSequence(s);
}

int Vm::openSequence(Thread& t) {
	clearSequence(sequence(t.recording));
	t.recording = 0;
	for (auto& slot : m_sequences) {
		if (slot) continue;
		void* data = m_host ? m_host->allocBytes(sizeof(Sequence)) : nullptr;
		const bool fromHost = data != nullptr;
#ifndef ARM9
		if (!data) data = malloc(sizeof(Sequence));
#endif
		if (!data) break;
		do { ++m_nextSequence; } while (!m_nextSequence || sequence(m_nextSequence));
		slot = new (data) Sequence{};
		slot->fromHost = fromHost;
		slot->height = 1;
		slot->handle = t.recording = m_nextSequence;
		return t.recording;
	}
	return 0;
}

Vm::Run* Vm::running(int actor) {
	for (auto& r : m_runs) if (r.depth && r.actor == actor) return &r;
	return nullptr;
}

void Vm::clearActorTasks(int actor,bool immediate) {
	if (actor<=0) return;
	if (const int slot=speechSlot(actor); slot>=0 && m_voices[slot].speechOp==0x05C1)
		clearVoice(slot);
	cancelRun(actor);
	leaveAttractor(actor);
	clearLook(actor);
	if (!m_host) return;
	if (immediate) m_host->taskClear(actor);
	else m_host->taskClearSmooth(actor);
}

void Vm::cancelRun(int actor) {
	if (actor==1) endJetpack();
	else if (m_host) {
		if (auto* c=m_host->actorCombat(actor)) c->jetpack=false;
	}
	if (auto* d=directTask(actor)) *d={};
	for (auto& a : m_spots) if (a.map() && a.actor == actor) clearSpot(a);
	cancelSocial(actor);
	if (auto* r=follower(actor)) stopRoute(*r);
	if (auto* p = pendingAnim(actor)) {
		const int op=p->slide.clip.task;
		if ((op==0x078F || op==0x07E1 || op==0x07CD) && m_host &&
		    m_host->doesCharExist(actor) && !m_host->isCharDead(actor)) m_host->taskStand(actor,0);
		*p = {};
	}
	if (auto* w = objectWalk(actor)) stopObjectWalk(*w);
	if (auto* r = running(actor)) {
		auto* s = r->stack[0].seq;
		*r = {};
		if (!s->handle) clearSequence(s);
	}
}

// CPedScriptedTaskRecord::GetStatus. Query live tasks, including
// secondary layers that can outlive the primary command.
bool Vm::standingStill(int actor) {
	return scriptTaskStatus(actor,0x05BA)==Performing;
}

int Vm::scriptTaskStatus(int actor,int command) {
	if (!m_host || actor<=0) return Finished;
	const auto* run=running(actor);
	const auto* d=directTask(actor);
	if (command==0x07A7 || command==-1) {
		const auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
		const bool equipped=actor==1 ? m_host->playerJetpack(m_rules.playerCombat.jetpack) : c && c->jetpack;
		if (equipped && !m_host->isCharDead(actor) && !m_host->charInAnyCar(actor))
			return Performing;
		if (command==0x07A7) return Finished;
	}
	if (command==-1) {
		if (run) return run->stage;
		if (d && d->command) {
			const int status=scriptTaskStatus(actor,d->command);
			if (status!=Finished) return status;
		}
		if (lookFor(actor) || speechSlot(actor)>=0) return Performing;
		for (int op : {0x0A1A,0x0967,0x04EB})
			if (m_host->animationCommand(actor,0x062E,nullptr,op)==1) return Secondary;
		return Finished;
	}
	if (command==0x0618 || command==0x07A0 || command==0x087D)
		return run && (command!=0x087D || run->stage==GroupStage) ? run->stage : Finished;
	if (command==0x074C || command==0x08A0) {
		for (const auto& a : m_spots)
			if (a.actor==actor && a.used && (command==0x08A0)==a.map())
				return a.arrived ? AttractorStage : Performing;
		return Finished;
	}
	if (command==0x05B9 || command==0x05BA) {
		if (run && run->current().op==command) return waiting(*run) ? Performing : Finished;
		return d && d->command==command && m_host->doesCharExist(actor) && !m_host->isCharDead(actor) &&
		       (d->duration<0 || m_timeMs-d->started<(uint32_t)d->duration) ? Performing : Finished;
	}
	if (command==0x05E2 && run && run->current().op==command) return waiting(*run) ? Performing : Finished;
	if (command==0x0A1A || command==0x0967 || command==0x04EB)
		return m_host->animationCommand(actor,0x062E,nullptr,command)==1 ? Secondary : Finished;
	if (const auto* p=pendingAnim(actor); p && p->slide.clip.task==command) {
		if (command==0x0605 || command==0x0812)
			return m_host->animationBlocked(actor) ? Dormant : Queued;
		return Performing;
	}
	if (command==0x05C1) {
		const int slot=speechSlot(actor);
		return slot>=0 && m_voices[slot].speechOp==0x05C1 ? Performing : Finished;
	}
	if (socialPending(actor,command)) return Performing;
	if (command==0x05C7 || command==0x06B0)
		for (const auto& a:m_spots) if (a.actor==actor && a.action==command && !a.arrived) return Performing;
	if (const auto* r=follower(actor); r && r->op==command)
		return Performing;
	if (command == 0x06E2 || command == 0x07C9) {
		const auto* w = objectWalk(actor);
		return w && w->op == command ? Performing : Finished;
	}
	if (const auto* g = lookFor(actor); g && g->op == command)
		return Performing;
	if (command==0x0676) return m_host->shuffling(actor) ? Performing : Finished;
	if (command == 0x0622 || command == 0x05BB || command == 0x0673 || command == 0x06A5)
		return m_host->recoveryTask(actor) == command ? Performing : Finished;
	if (command==0x078F || command==0x07CD || command==0x07E1)
		return actor==1 && command==0x078F && m_host->playerClimbing() ? Performing : Finished;
	if (command == 0x05BC)
		return m_host->jumping(actor) ? Performing : Finished;
	if ((command==0x0633 || command==0x05CB || command==0x05DE) && (run ? run->current().op!=command : !d || d->command!=command)) return Finished;
	if (command == 0x05CB || command == 0x05CA || command == 0x05CD || command == 0x0633 || command == 0x072A || command == 0x072B)
		return m_host->passengerBusy(actor) ? Performing : Finished;
	if (command==0x05DE || command==0x05E2 || command==0x0639 || command==0x06BA || AimOrder::handles(command) || (command>=0x05D9 && command<=0x05DC) || command==0x0751 ||
	         command==0x06E4 || command==0x0772 || command==0x0850 || command==0x0859 ||
	         command==0x0A2E || command==0x06C7 || command == 0x0635 || command == 0x0668 ||
	         command == 0x06E1 || command == 0x06A8 || command == 0x05C9 || command == 0x05D2 || command == 0x05DD ||
	         command == 0x05CF || command == 0x05D1 || command == 0x05D3 || command == 0x05F5 || command == 0x0603)
		return m_host->walkActive(actor, command) ? Performing : Finished;
	return (int)m_host->animationCommand(actor,0x062E,nullptr,(float)command);
}

void Vm::submit(Thread& t, int actor, const Task& task) {
	if (t.faulted) return;
	if (actor == -1) {
		auto* s = sequence(t.recording);
		if (s && !s->closed && s->count < 8) {
			if (task.routed()) ++task.route.path->refs;
			s->tasks[s->count++] = task;
		}
		return;
	}
	if (!m_host) return;
	if (task.op != 0x04EB && task.op != 0x085B && task.op != 0x099F && task.op != 0x07BC && task.op != 0x05C1 && task.op != 0x0A1A && task.op != 0x05BF && task.op != 0x05C0 && task.op != 0x0655 && task.op != 0x06A9) {
		cancelRun(actor);
		if (auto* d=directTask(actor)) {
			d->command=task.op;
			if (task.op==0x05B9 || task.op==0x05BA) {
				d->started=m_timeMs;
				d->duration=task.args[0].i;
			}
		}
	}
	startTask(actor, task);
}

Vm::ObjectWalk* Vm::objectWalk(int actor) {
	for (auto& w : m_objectWalks) if (w.op && w.actor == actor) return &w;
	return nullptr;
}

void Vm::stopObjectWalk(ObjectWalk& w) {
	if (m_host && m_host->walkActive(w.actor,w.op)) m_host->taskClear(w.actor);
	w = {};
}

// CTaskComplexGoToPointAndStandStill / CTaskComplexPickUpObject.
// Refresh the goal only if the prop has moved since the last walk request.
void Vm::updateObjectWalk(ObjectWalk& w, uint32_t ms) {
	const auto* o = m_host->objects.get(w.object);
	float x,y,z;
	if (!o || !o->health || o->removal || m_host->isCharDead(w.actor) || m_host->charInAnyCar(w.actor) ||
	    (o->area != 13 && o->area != m_host->charArea(w.actor)) ||
	    (w.op == 0x07C9 && o->parent != Parent::None) ||
	    !m_host->getCharPos(w.actor,x,y,z)) {
		stopObjectWalk(w);
		return;
	}
	const float dx=x-o->pos[0], dy=y-o->pos[1];
	const float from[]={x,y,z+1.f},to[]={o->pos[0],o->pos[1],o->pos[2]+1.f};
	if (dx*dx+dy*dy <= w.radius*w.radius && fabsf(z-o->pos[2]) <= 2.f &&
	    (w.op!=0x06E2 || m_host->clearSight(from,to,Sight::Buildings))) {
		const auto done = w;
		stopObjectWalk(w);
		if (done.op==0x06E2) {
			m_host->taskStand(done.actor,-1);
			if (dx || dy) m_host->setCharHeading(done.actor,atan2f(dx,-dy)*57.29578f);
		}
		if (done.op == 0x07C9) {
			Task pick{};
			pick.op = 0x070A;
			pick.carry = {};
			pick.carry.object = done.object;
			pick.carry.bone = 24;
			startTask(done.actor,pick);
		}
		return;
	}
	if (w.timeout >= 0) {
		if (ms >= uint32_t(w.timeout)) { stopObjectWalk(w); return; }
		w.timeout -= int(ms);
	}
	if (!isfinite(w.x) || fabsf(o->pos[0]-w.x) > .25f || fabsf(o->pos[1]-w.y) > .25f || fabsf(o->pos[2]-w.z) > .25f) {
		w.x=o->pos[0]; w.y=o->pos[1]; w.z=o->pos[2];
		m_host->taskWalk(w.actor,w.x,w.y,o->pos[2],4,w.op,w.timeout);
	}
	if (!m_host->walkActive(w.actor,w.op)) w = {};
}

void Vm::advanceObjects(uint32_t ms) {
	for (int i=0; i<ObjectPool::Capacity; ++i) {
		auto& o = m_host->objects.slots[i];
		if (o.used && o.released && !o.removal) {
			// Released props stay usable nearby. Retire distant props only
			// after an uninterrupted grace period out of view.
			float x,y,z;
			m_host->getPlayerPos(x,y,z);
			const float dx=o.pos[0]-x, dy=o.pos[1]-y, dz=o.pos[2]-z;
			const bool away=!world::visibleInArea(o.area,m_host->objectArea()) ||
			                dx*dx+dy*dy+dz*dz > 40.f*40.f;
			if (!away || !m_host->objects.disposable(i+1) || m_host->onScreen(true,i+1))
				o.unusedMs=0;
			else if (ms >= 5000u-o.unusedMs) {
				entityRemoved(Parent::Object,i+1);
				m_host->deleteObject(i+1);
				continue;
			} else o.unusedMs+=ms;
		}
		if (o.used && o.anim.end && o.anim.speed != 0) {
			auto& a = o.anim;
			const int64_t step = (int64_t)(ms * 60.f * a.speed);
			const int64_t next = a.time + step;
			if (step && (next >= a.end || next < 0)) {
				if (a.loop) a.time = (next % a.end + a.end) % a.end;
				else if (a.hold) { a.time = next < 0 ? 0 : a.end; a.speed = 0; }
				else { a = {}; m_host->releaseObjectClip(i+1); }
			} else a.time = (int32_t)next;
			o.dirty = true;
		}
		if (!o.used || !o.removal) continue;
		if (ms >= o.removal) {
			entityRemoved(Parent::Object,i+1);
			m_host->deleteObject(i+1);
		} else {
			o.removal -= ms;
			o.dirty = true;
		}
	}
	for (auto& w : m_objectWalks) if (w.op) updateObjectWalk(w,ms);
}

Vm::PendingAnim* Vm::pendingAnim(int actor) {
	for (auto& p : m_pendingAnim) if (p.slide.clip.task && p.actor == actor) return &p;
	return nullptr;
}

bool Vm::canDuck(int actor) {
	const auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
	return !c || !c->noDuck;
}

// CTaskSimpleSwim. Keep the script state, stroke and movement in sync.
void Vm::swimPose(PendingAnim& p,int state,float speed) {
	const bool change=p.swimState!=state;
	p.swimState=state;
	if (p.actor==1) return;
	const char* name=state==4 || state==3 ? "Swim_Under" : state==5 ? "Swim_Glide" :
	                 state==2 ? "SWIM_crawl" : state==0 ? "Swim_Tread" : "Swim_Breast";
	if (change || p.elapsed) {
		Animation clip{"","swim",0x07E1,-1,8,true,true,true,false,false,false};
		strcpy(clip.name,name);
		m_host->requestAnimation("swim");
		if (m_host->deferAnimation(p.actor,clip)) { p.elapsed=1; return; }
		p.elapsed=0;
		m_host->playAnimation(p.actor,clip);
	}
	m_host->animationCommand(p.actor,0x0393,name,state ? speed : 1.f);
}

void Vm::advancePendingAnim(uint32_t ms) {
	for (auto& p : m_pendingAnim) {
		const auto& s = p.slide;
		const int actor = p.actor;
		if (!s.clip.task) continue;
		if (!m_host->doesCharExist(actor) || m_host->isCharDead(actor)) { p = {}; continue; }
		if (s.clip.task == 0x0605 || s.clip.task == 0x0812) {
			if (!m_host->deferAnimation(actor,s.clip)) m_host->playAnimation(actor,s.clip);
			else if (m_host->animationBlocked(actor)) continue;
			else if (ms < 2000-p.elapsed) { p.elapsed+=ms; continue; }
			p={};
			continue;
		}
		if (s.clip.task == 0x0829) {
			if (m_host->animationCommand(actor, 0x062E, nullptr, 0x0829) == 1) continue;
			p = {};
			m_host->taskDie(actor, true);
			continue;
		}
		float x, y, z;
		if (!m_host->getCharPos(actor, x, y, z) || m_host->charInAnyCar(actor)) { p = {}; continue; }
		if (s.clip.task==0x078F) {
			// CTaskSimpleClimb. Lift before moving across the lip of the wall.
			p.elapsed+=ms;
			const float t=fminf(1.f,(float)p.elapsed/s.clip.ms);
			const float across=fmaxf(0.f,(t-.4f)/.6f);
			m_host->moveScripted(actor,p.start[0]+(s.x-p.start[0])*across,
			                     p.start[1]+(s.y-p.start[1])*across,
			                     p.start[2]+(s.z-p.start[2])*fminf(1.f,t*1.5f));
			if (t>=1.f) { m_host->taskStand(actor,0); p={}; }
			continue;
		}
		if (s.clip.task==0x07E1) {
			const float dx=s.x-x,dy=s.y-y;
			const float dist=sqrtf(dx*dx+dy*dy);
			const auto* policy=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
			const float rate=policy ? policy->swimScale()/256.f : 1.f;
			const float step=ms*.002f*rate;
			const float k=dist>.01f ? fminf(1.f,step/dist) : 1.f;
			float level;
			if (m_host->charArea(actor) || !m_host->swimSurface(x+dx*k,y+dy*k,level)) {
				m_host->taskStand(actor,0); p={}; continue;
			}
			const float surface=level-1.1f;
			const float target=fminf(surface,s.z);
			const float dz=target-z;
			const float next=z+fmaxf(-step,fminf(step,dz));
			const int state=!rate ? 0 : next<level-1.6f ? (z>=level-1.6f ? 3 : dz>.05f ? 5 : 4) :
			                dz>.05f && z<surface-.1f ? 5 : rate>1.5f ? 2 : 1;
			if (state!=p.swimState || p.elapsed) swimPose(p,state,rate);
			m_host->moveScripted(actor,x+dx*k,y+dy*k,next);
			if (k>=1.f && fabsf(dz)<=step) { m_host->taskStand(actor,0); p={}; }
			continue;
		}
		const float dx = s.x-x, dy = s.y-y, dz = s.z-z;
		const float distance = sqrtf(dx*dx + dy*dy + dz*dz);
		const float step = s.speed * ms * .001f;
		if (distance > step && distance > .01f) {
			const float k = step / distance;
			// A slide is continuous. Teleporting each step restarts CJ's collision wait.
			m_host->moveScripted(actor,x+dx*k,y+dy*k,z+dz*k);
			continue;
		}
		m_host->moveScripted(actor,s.x,s.y,s.z);
		m_host->turnChar(actor, s.heading);
		if (s.clip.task==0x07CD) m_host->taskStand(actor,0);
		else m_host->playAnimation(actor, s.clip);
		p = {};
	}
}

bool Vm::touchingActors(int first,int second) {
	if (!m_host || first==second || !m_host->doesCharExist(first) || !m_host->doesCharExist(second) ||
	    !world::shareArea(m_host->charArea(first),m_host->charArea(second)) ||
	    !m_host->contactEnabled(Parent::Char,first) || !m_host->contactEnabled(Parent::Char,second) ||
	    m_host->charInAnyCar(first) ||
	    m_host->charInAnyCar(second)) return false;
	if (contacts::recent.hit(m_host->contactSlot(Parent::Char,first),m_host->contactSlot(Parent::Char,second))) return true;
	float x,y,z,a,b,c;
	if (!m_host->getCharPos(first,x,y,z) || !m_host->getCharPos(second,a,b,c)) return false;
	// Two vertical capsules, including a small tolerance for separation by physics.
	const float heightA=m_host->prone(first) ? .45f : 1.55f;
	const float heightB=m_host->prone(second) ? .45f : 1.55f;
	const float dz=fmaxf(0,fmaxf(z+.35f-c-heightB,c+.35f-z-heightA));
	return (x-a)*(x-a)+(y-b)*(y-b)+dz*dz<=.71f*.71f;
}

bool Vm::socialPending(int actor,int op) const {
	for (const auto& s:m_social) if (s.op==op && op && (s.actor==actor || (s.phase && s.partner==actor && (actor!=1 || op==0x0823)))) return true;
	return false;
}

void Vm::cancelSocial(int actor) {
	for (auto& s:m_social) if (s.op && (s.actor==actor || (s.partner && s.partner==actor))) {
		if (s.phase && m_host) {
			m_host->stopSocialClip(s.actor,s.op);
			if (s.partner!=1 || s.op==0x0823) m_host->stopSocialClip(s.partner,s.op);
		}
		if (s.approaching && m_host && m_host->walkActive(s.actor,s.op)) m_host->taskClear(s.actor);
		s={};
	}
}

void Vm::advanceSocial(uint32_t ms) {
	for (auto& s:m_social) {
		if (!s.op) continue;
		const bool greet=s.op==0x0823, chat=s.op==0x0677;
		const char* block=greet ? "gangs" : "riot";
		const int actor=s.actor, partner=s.partner;
		auto onFoot=[&](int h) {
			return m_host->doesCharExist(h) && !m_host->isCharDead(h) && !m_host->charInAnyCar(h);
		};
		if (!onFoot(actor) || ((greet || chat) && (!onFoot(partner) ||
		    !world::shareArea(m_host->charArea(actor),m_host->charArea(partner)) ||
		    !m_host->socialReady(actor) || !m_host->socialReady(partner))) || ms>=8000-s.elapsed) { cancelSocial(actor); continue; }
		s.elapsed+=ms;
		if (!chat && !s.phase && !m_host->animationLoaded(block)) {
			if (s.elapsed>=2000) cancelSocial(actor);
			continue;
		}
		if (!greet && !chat) {
			m_host->playAnimation(actor,{"RIOT_ANGRY","riot",s.op,-1,8,false,true,true,false,false,false});
			s={};
			continue;
		}
		float x,y,z,tx,ty,tz;
		if (!m_host->getCharPos(actor,x,y,z) || !m_host->getCharPos(partner,tx,ty,tz) ||
		    fabsf(z-tz)>1.5f) { cancelSocial(actor); continue; }
		const float dx=tx-x,dy=ty-y,d2=dx*dx+dy*dy;
		if (!isfinite(d2) || d2<.04f || (chat && d2>36.f)) { cancelSocial(actor); continue; }
		if (greet && !s.phase && d2>1.35f*1.35f) {
			const float mx=tx-s.goalX,my=ty-s.goalY;
			if (actor==1) { cancelSocial(actor); continue; }
			if (!s.approaching || (s.elapsed>=s.nextCheck && mx*mx+my*my>.25f)) {
				const float k=.85f/sqrtf(d2);
				m_host->taskWalk(actor,tx-dx*k,ty-dy*k,tz,s.approach>1.f ? 6 : 4,s.op,8000-s.elapsed);
				s.goalX=tx; s.goalY=ty; s.nextCheck=s.elapsed+250;
				s.approaching=true;
			} else if (!m_host->walkActive(actor,s.op) && mx*mx+my*my<=.25f) cancelSocial(actor);
			continue;
		}
		const bool check=!s.phase || s.elapsed>=s.nextCheck;
		if ((greet && (d2>2.56f || fabsf(z-tz)>.55f)) || (check &&
		    !m_host->spots(actor,partner,false))) { cancelSocial(actor); continue; }
		if (s.approaching && m_host->walkActive(actor,s.op)) m_host->taskClear(actor);
		s.approaching=false;
		if (!s.phase) s.elapsed=0;
		if (check) s.nextCheck=s.elapsed+250;
		if (s.phase) {
			if (m_host->animationCommand(actor,0x062E,nullptr,s.op)!=1 ||
			    ((partner!=1 || greet) && m_host->animationCommand(partner,0x062E,nullptr,s.op)!=1) ||
			    (chat && s.elapsed>=3600)) { cancelSocial(actor); continue; }
			if (greet || (!check && (s.phase==2 || s.elapsed<1800))) continue;
		}
		if (chat) {
			const float heading=atan2f(-dx,dy)*RAD_TO_DEG;
			m_host->turnChar(actor,heading);
			if (partner!=1) m_host->turnChar(partner,heading+180.f);
			const int phase=s.elapsed<1800 ? 1 : 2;
			if (phase==s.phase) continue;
			s.phase=phase;
			auto gesture=[&](int h,bool speak) {
				Animation clip{"","ped",s.op,-1,8,true,true,true,false,false,false};
				strcpy(clip.name,speak ? "IDLE_chat" : "IDLE_stance");
				m_host->playAnimation(h,clip);
			};
			const bool lead=bool(s.style)==(phase==1);
			gesture(actor,lead);
			if (partner!=1) gesture(partner,!lead);
			continue;
		}
		s.phase=1;
		if (dx || dy) {
			const float heading=atan2f(-dx,dy)*RAD_TO_DEG;
			m_host->turnChar(actor,heading);
			m_host->turnChar(partner,heading+180.f);
		}
		// Style C has distinct initiator and receiver clips in gangs.ifp.
		static const char* const names[]={"hndshkaa","hndshkba","hndshkca","hndshkda","hndshkea","hndshkfa"};
		const int style=(unsigned)s.style<6 ? s.style : 2;
		Animation clip{"","gangs",s.op,-1,8,false,true,true,false,false,false};
		strcpy(clip.name,names[style]);
		m_host->playAnimation(actor,clip);
		if (style==2) strcpy(clip.name,"hndshkcb");
		m_host->playAnimation(partner,clip);
	}
}

void Vm::startTask(int actor, const Task& task) {
	if (AimOrder::handles(task.op)) {
		m_host->taskAimOrder(actor,task.op,task.aim);
		return;
	}
	if (task.routed()) {
		if (!m_host->doesCharExist(actor) || m_host->isCharDead(actor)) return;
		for (auto& r:m_followers) if (!r.op) {
			r.task=task.route;
			r.actor=actor;
			r.op=task.op;
			++r.task.path->refs;
			if (r.op==0x06BB || r.op==0x07E7) {
				r.task.car=m_host->driveVehicle(actor,r.task.car,r.task.model);
				if (r.task.car<=0 || m_host->isCarDead(r.task.car)) { stopRoute(r); return; }
			}
			routeLeg(r);
			break;
		}
		return;
	}
	const auto* a = task.args;
	switch (task.op) {
	case 0x099F:
		if (auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor)) c->ignoreRange=a[0].i!=0;
		break;
	case 0x07BC: {
		Reaction reaction{};
		if (decisionReaction(a[0].i,reaction) && m_host->doesCharExist(actor))
			m_host->setCharReaction(actor,a[0].i,reaction);
		break;
	}
	case 0x08A0:
		if (actor > 0) mapUser(task.point,actor);
		break;
	case 0x074C:
		if (auto* p = spot(a[0].i)) useAttractor(actor, *p, false);
		break;
	case 0x07A7: {
		if (m_host->isCharDead(actor) || m_host->charInAnyCar(actor)) break;
		auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
		if (c) {
			m_host->taskClear(actor);
			c->jetpack=true;
		}
		break;
	}
	// CTaskSimplePause only waits on its timer. Unlike StandStill it
	// must not stop the body clip, reset a seat or force a standing pose.
	case 0x05B9: break;
	case 0x05BA: m_host->taskStandStill(actor, a[0].i); break;
	case 0x05CA: case 0x05CB:
		m_host->boardCar(actor, a[0].i, a[1].i, task.op == 0x05CB ? -2 : a[2].i, a[3].i);
		break;
	case 0x072A: m_host->taskEnterDriver(actor, a[0].i, -1, true); break;
	case 0x0688:
		m_host->threatScanner(actor, a[0].i != 0, a[1].i != 0, a[2].i != 0);
		break;
	case 0x0729: { // CTaskComplexUseMobilePhone
		const bool start = a[0].i != 0;
		const bool active = m_host->animationCommand(actor, 0x062E, nullptr, task.op) == 1;
		const bool lowering = active && m_host->animationCommand(actor, 0x0611, "phone_out", 0) != 0;
		if (start == (active && !lowering)) break;
		Animation clip{"phone_in", "ped", task.op, -1, 8, false, true, true, false, false, false};
		if (!start) strcpy(clip.name, "phone_out");
		m_host->playAnimation(actor, clip);
		break;
	}
	case 0x05BB: // TASK_FALL_AND_GET_UP
		m_host->taskRecover(actor, task.op, a[0].i != 0, 0, 0, a[1].i);
		break;
	case 0x06A5: // TASK_DIVE_FROM_ATTACHMENT_AND_GET_UP
		m_host->updateAttachments();
		if (m_host->detachChar(actor)) m_host->taskRecover(actor, task.op, true, 0, 0, a[0].i);
		break;
	case 0x0673: // TASK_DIVE_AND_GET_UP
		m_host->taskRecover(actor, task.op, true, a[0].f, a[1].f, a[2].i);
		break;
	case 0x078F: // TASK_CLIMB
	case 0x07E1: { // TASK_SWIM_TO_COORD
		if (!m_host->doesCharExist(actor) || m_host->isCharDead(actor) || m_host->charInAnyCar(actor)) break;
		const bool climb=task.op==0x078F;
		if (climb && actor==1) { m_host->climbPlayer(); break; }
		float x,y,z,tx,ty,tz;
		if (!m_host->getCharPos(actor,x,y,z)) break;
		if (climb) {
			if (!m_host->climbTarget(actor,tx,ty,tz)) break;
		} else {
			tx=a[0].f; ty=a[1].f; tz=a[2].f;
			if (!isfinite(tx) || !isfinite(ty) || !isfinite(tz) || fabsf(tx)>32768 || fabsf(ty)>32768 || fabsf(tz)>32768 || m_host->charArea(actor) ||
			    !m_host->charInWater(actor)) break;
		}
		for (auto& p : m_pendingAnim) if (!p.slide.clip.task) {
			p={};
			p.actor=actor;
			p.start[0]=x; p.start[1]=y; p.start[2]=z;
			auto& s=p.slide;
			s.x=tx; s.y=ty; s.z=tz;
			s.clip.task=task.op;
			m_host->taskStand(actor,-1);
			if (climb) {
				const bool high=tz-z>1.45f;
				s.clip.ms=high ? 600 : 367;
				Animation clip{"CLIMB_Stand","ped",task.op,s.clip.ms,8,false,true,true,false,false,false};
				if (high) strcpy(clip.name,"CLIMB_Pull");
				m_host->playAnimation(actor,clip);
			} else {
				if (tx!=x || ty!=y) m_host->turnChar(actor,atan2f(x-tx,ty-y)/DEG_TO_RAD);
				const auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
				const float rate=c ? c->swimScale()/256.f : 1.f;
				p.swimState=6;
				swimPose(p,!rate ? 0 : rate>1.5f ? 2 : 1,rate);
			}
			break;
		}
		break;
	}
	case 0x05BC:
		m_host->taskJump(actor, a[0].i != 0);
		break;
	case 0x05BE: case 0x0762:
		clearLook(actor);
		m_host->taskDie(actor, task.op == 0x0762);
		break;
	case 0x04EB:
		if (!a[0].i || canDuck(actor)) m_host->toggleDuck(actor, a[0].i != 0);
		break;
	case 0x05C2: // TASK_SHAKE_FIST
	case 0x0823: { // TASK_GREET_PARTNER
		const bool greet=task.op==0x0823;
		if (actor<=0 || !m_host->doesCharExist(actor) || m_host->isCharDead(actor) ||
		    m_host->charInAnyCar(actor)) break;
		if (greet && (actor==a[0].i || !m_host->doesCharExist(a[0].i) ||
		    m_host->isCharDead(a[0].i) || m_host->charInAnyCar(a[0].i))) break;
		cancelSocial(actor);
		if (greet) cancelSocial(a[0].i);
		for (auto& s:m_social) if (!s.op) {
			s.actor=actor;
			s.op=task.op;
			if (greet) { s.partner=a[0].i; s.approach=a[1].f; s.style=a[2].i; }
			m_host->requestAnimation(greet ? "gangs" : "riot");
			advanceSocial(0);
			break;
		}
		break;
	}
	case 0x05C7: // TASK_USE_ATM
	case 0x06B0: { // TASK_SIT_DOWN
		if (!m_host->doesCharExist(actor) || m_host->isCharDead(actor) || m_host->charInAnyCar(actor)) break;
		const int duration=task.op==0x06B0 ? a[0].i : -1;
		// An attached sequence already owns its location and heading.
		for (const auto& point:m_spots) if (point.actor==actor && !point.map() && point.arrived) {
			playActivity(actor,task.op,duration);
			return;
		}
		float x,y,z;
		ObjectPose pose{};
		const int id=m_host->getCharPos(actor,x,y,z) ?
		    m_host->streetFurniture(0,task.op,x,y,z,2.5f,pose) : 0;
		if (id) visitFurniture(actor,id,pose,duration,task.op==0x06B0 ? "BENCH" : "ATM");
		else playActivity(actor,task.op,duration);
		break;
	}
	case 0x05BD: case 0x05C3: case 0x05C5: case 0x05C8: {
		if (m_host->isCharDead(actor) || m_host->charInAnyCar(actor)) break;
		if (task.op==0x05C5 && !canDuck(actor)) break;
		const bool timed = task.op == 0x05BD || task.op == 0x05C5;
		Animation clip{"", "ped", task.op, timed ? a[0].i : -1, 8, timed, true, true, false, false, false};
		strcpy(clip.name, task.op == 0x05BD ? "IDLE_tired" : task.op == 0x05C3 ? "cower" :
		                  task.op == 0x05C5 ? "DUCK_cower" : "XPRESSscratch");
		m_host->playAnimation(actor, clip);
		break;
	}
	case 0x05C4:
		m_host->playAnimation(actor, {"handsup", "ped", task.op, a[0].i, 8, false, true, true, false, false, false});
		break;
	case 0x0647: clearLook(actor); break;
	case 0x05BF: case 0x05C0: case 0x0655: case 0x06A9: {
		clearLook(actor);
		const Parent kind = task.op == 0x05BF ? Parent::Char : task.op == 0x05C0 ? Parent::Car :
		                    task.op == 0x0655 ? Parent::Object : Parent::None;
		if (kind == Parent::Char && actor == a[0].i) break;
		for (auto& g : m_looks) if (!g.op) {
			g.op = task.op;
			g.actor = actor;
			g.kind = kind;
			if (kind == Parent::None) {
				g.x = a[0].f; g.y = a[1].f; g.ms = a[3].i;
			} else {
				g.target = a[0].i; g.ms = a[1].i;
			}
			updateLook(g, 0);
			break;
		}
		break;
	}
	case 0x0635: m_host->taskAim(actor,a[0].i,a[1].i); break;
	case 0x0668:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f))
			m_host->taskShootPoint(actor,a[0].f,a[1].f,a[2].f,a[3].i);
		break;
	case 0x05C9: m_host->taskLook(actor, a[0].i); break;
	case 0x06E1: m_host->carMission(actor,a[0].i,a[1].i,a[2].i,a[3].f,a[4].i); break;
	case 0x05C1: say(actor,a[0].i,task.op); break;
	case 0x06C7: if (actor>0) m_host->tempDrive(actor,a[0].i,a[1].i,a[2].i); break;
	case 0x05D2: m_host->taskDriveWander(actor, a[0].i, a[1].f, a[2].i); break;
	case 0x06A8: m_host->taskOffset(actor,a[0].i,a[1].i,a[2].f,a[3].f); break;
	case 0x05DD:
		if (isfinite(a[1].f)) m_host->taskFlee(actor, a[0].i, a[1].f, a[2].i);
		break;
	case 0x0633:
		m_host->taskLeaveAny(actor);
		break;
	case 0x05D9: case 0x0772:
		if (isfinite(a[2].f)) m_host->taskApproach(actor,task.op,a[0].i,a[1].i,fmaxf(.4f,a[2].f));
		break;
	case 0x0850: case 0x0859:
		m_host->taskApproach(actor,task.op,a[0].i,-1,task.op==0x0850 ? 1.2f : .65f);
		break;
	case 0x05DA: case 0x05DC:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f) && isfinite(a[3].f))
			m_host->taskEscape(actor,task.op,0,a[0].f,a[1].f,a[2].f,a[3].f,a[4].i,0);
		break;
	case 0x05DB: case 0x0751:
		if (isfinite(a[1].f) && (task.op!=0x0751 || isfinite(a[6].f)))
			m_host->taskEscape(actor,task.op,a[0].i,0,0,0,a[1].f,a[2].i,task.op==0x0751 ? a[6].f : 0,
			                   task.op==0x0751 && a[3].i,task.op==0x0751 ? a[4].i : 0,task.op==0x0751 ? a[5].i : 0);
		break;
	case 0x0A2E:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f) && isfinite(a[5].f))
			m_host->taskPathRadius(actor,a[0].f,a[1].f,a[2].f,a[3].i,a[4].i,fmaxf(.05f,a[5].f));
		break;
	case 0x0622: m_host->taskBailout(actor, a[0].i); break;
	case 0x05D1:
		if (isfinite(a[1].f) && isfinite(a[2].f) && isfinite(a[3].f) && isfinite(a[4].f))
			m_host->driveTo(actor,a[0].i,a[1].f,a[2].f,a[3].f,a[4].f,
			                unsigned(a[5].i)<=3 ? DriveMode(a[5].i) : DriveMode::Normal,a[6].i,a[7].i);
		break;
	case 0x072B: m_host->warpPassenger(actor,a[0].i,a[1].i); break;
	case 0x0676: m_host->shuffleSeat(actor,a[0].i); break;
	case 0x05CF: m_host->leaveAndFlee(actor,a[0].i,a[1].f,a[2].f,a[3].f); break;
	case 0x05CD: m_host->taskLeaveCar(actor, a[0].i); break;
	case 0x05DE: m_host->taskWander(actor); break;
	case 0x085B: m_host->actorPolicy(actor,0x0816,a[0].i!=0); break;
	case 0x0638: m_host->taskStay(actor, a[0].i != 0); break;
	case 0x0603:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f))
			m_host->taskAnyMeans(actor, a[0].f, a[1].f, a[2].f, a[3].i, a[4].i);
		break;
	case 0x05D3: case 0x05F5:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f))
			m_host->taskWalk(actor, a[0].f, a[1].f, a[2].f, a[3].i, task.op, a[4].i);
		break;
	case 0x05D4: m_host->turnChar(actor, a[0].f); break;
	case 0x06E4: m_host->taskApproach(actor,task.op,a[0].i,-1,1.8f); break;
	case 0x05E2: m_host->taskKillChar(actor, a[0].i); break;
	case 0x06E2: case 0x07C9:
		for (auto& w : m_objectWalks) if (!w.op) {
			w = {actor,a[0].i,a[1].i,a[2].f,NAN,NAN,NAN,task.op};
			updateObjectWalk(w,0);
			break;
		}
		break;
	case 0x09A0: case 0x070A: {
		const auto& c = task.carry;
		auto* o = m_host->objects.get(c.object);
		if (!o || o->removal || !o->health || m_host->isCharDead(actor)) break;
		const int hand = task.op == 0x09A0 ? 2 : 1;
		if (o->hand && (o->parentHandle != actor || o->hand != hand)) break;
		auto* old = m_host->objects.held(actor,hand);
		for (float v : c.offset) if (!isfinite(v)) return;
		ObjectPose local{};
		memcpy(local.pos,c.offset,sizeof local.pos);
		local.rotate(0,0,0);
		if (!m_host->attachObject(c.object,Parent::Char,actor,local)) break;
		if (old && old != o) m_host->dropHeld(actor,hand,false);
		o->hand = hand;
		o->holdNode = uint8_t(c.bone);
		o->holdFlags = uint8_t(c.orientation);
		m_host->updateAttachments();
		if (c.name[0] && strcmp(c.name,"NULL")) {
			Animation anim{};
			memcpy(anim.name,c.name,sizeof c.name);
			memcpy(anim.block,c.block,sizeof c.block);
			anim.task = task.op;
			anim.ms = c.ms;
			anim.blend = 4;
			m_host->playAnimation(actor,anim);
		}
		break;
	}
	case 0x07CD:
	case 0x0804: // CTaskComplexGoToPointAndStandStill followed by the named clip
	case 0x0829: {
		if (!m_host->doesCharExist(actor) || m_host->isCharDead(actor)) break;
		const bool death = task.op == 0x0829;
		if (death) {
			clearLook(actor);
			m_host->playAnimation(actor, task.anim);
		}
		for (auto& p : m_pendingAnim) if (!p.slide.clip.task) {
			p.actor = actor;
			if (death) p.slide.clip = task.anim;
			else { p.slide = task.slide; m_host->taskStand(actor, -1); }
			return;
		}
		if (death) m_host->taskDie(actor, true);
		break;
	}
	case 0x0605: case 0x0812:
		if (m_host->deferAnimation(actor,task.anim)) {
			for (auto& p : m_pendingAnim) if (!p.slide.clip.task) {
				p.actor=actor;
				p.slide.clip=task.anim;
				p.elapsed=0;
				break;
			}
			break;
		}
		[[fallthrough]];
	case 0x088A:
	case 0x06E3: case 0x0A1A: m_host->playAnimation(actor, task.anim); break;
	case 0x0639:
		if (actor!=a[0].i && m_host->doesCharExist(a[0].i))
			m_host->taskFace(actor,a[0].i,0,0);
		break;
	case 0x06BA:
		if (isfinite(a[0].f) && isfinite(a[1].f) && isfinite(a[2].f))
			m_host->taskFace(actor,0,a[0].f,a[1].f);
		break;
	case 0x0677: {
		const int partner=a[0].i;
		if (actor<=0 || partner<=0 || actor==partner) break;
		cancelSocial(actor);
		cancelSocial(partner);
		for (auto& s:m_social) if (!s.op) {
			s.actor=actor; s.partner=partner; s.style=a[1].i!=0; s.op=task.op;
			advanceSocial(0);
			break;
		}
		break;
	}
	case 0x0A1D: {
		float x,y,z,tx,ty,tz;
		if (!m_host->getCharPos(actor,x,y,z) || !m_host->getCharPos(a[0].i,tx,ty,tz)) break;
		if (x!=tx || y!=ty) m_host->turnChar(actor,atan2f(x-tx,ty-y)*RAD_TO_DEG);
		m_host->playAnimation(actor, {"endchat_01", "ped", task.op, -1, 8, false, true, true, false, false, false});
		break;
	}
	}
}

void Vm::perform(Thread& thread, int actor, Sequence* s, int first, int last, TaskStage stage) {
	if (thread.faulted || !s || !s->closed || first < 0 || first >= s->count) return;
	if (last < 0 || last >= s->count) last = s->count - 1;
	if (last < first) return;
	const Cursor cursor{s, (uint8_t)first, (uint8_t)first, (uint8_t)last};
	if (actor == -1) {
		// Only closed children may be attached, so the graph cannot cycle.
		auto* parent = sequence(thread.recording);
		if (!parent || parent->closed || parent->count == 8 || s->height >= MAX_SEQUENCE_DEPTH) return;
		auto& task = parent->tasks[parent->count++];
		task.op = 0x0618;
		task.child = cursor;
		++s->parents;
		if (parent->height <= s->height) parent->height = s->height + 1;
		return;
	}
	if (!m_host || !m_host->doesCharExist(actor) || m_host->isCharDead(actor)) return;
	runSequence(actor,cursor,stage);
}

void Vm::runSequence(int actor, Cursor cursor, TaskStage stage) {
	cancelRun(actor);
	for (auto& r : m_runs) {
		if (r.depth) continue;
		r.actor = actor;
		r.depth = 1;
		r.stage = stage;
		r.stack[0] = cursor;
		startCurrent(r);
		return;
	}
}

void Vm::startCurrent(Run& r) {
	while (r.current().nested()) {
		r.stack[r.depth] = r.current().child;
		++r.depth;
	}
	r.started = m_timeMs;
	startTask(r.actor, r.current());
}

bool Vm::waiting(const Run& r) {
	const auto& task = r.current();
	if (task.routed()) return follower(r.actor)!=nullptr;
	const auto* a = task.args;
	const uint32_t elapsed = m_timeMs - r.started;
	switch (task.op) {
	case 0x05BF: case 0x05C0: case 0x0655: case 0x06A9: {
		const auto* g = lookFor(r.actor);
		return g && g->op == task.op;
	}
	case 0x06E2: case 0x07C9: return objectWalk(r.actor) != nullptr;
	case 0x07A7: {
		const auto* c=r.actor==1 ? &m_rules.playerCombat : m_host->actorCombat(r.actor);
		return c && c->jetpack && !m_host->isCharDead(r.actor);
	}
	case 0x05B9: case 0x05BA: return a[0].i < 0 || elapsed < (uint32_t)a[0].i;
	case 0x05C1: {
		const int slot=speechSlot(r.actor);
		return slot>=0 && m_voices[slot].speechOp==task.op;
	}
	case 0x0729:
		if (a[0].i) return m_host->animationCommand(r.actor, 0x0611, "phone_in", 0) != 0;
		return m_host->animationCommand(r.actor, 0x0611, "phone_out", 0) != 0;
	case 0x0676: return m_host->shuffling(r.actor);
	case 0x0622: case 0x05BB: case 0x0673: case 0x06A5: return m_host->recoveryTask(r.actor) == task.op;
	case 0x078F:
		if (r.actor==1) return m_host->playerClimbing();
		[[fallthrough]];
	case 0x07CD: case 0x07E1: return pendingAnim(r.actor)!=nullptr;
	case 0x05BC: return m_host->jumping(r.actor);
	case 0x05BD: case 0x05C3: case 0x05C5: case 0x05C8:
	case 0x05C7: case 0x06B0:
		for (const auto& p:m_spots) if (p.actor==r.actor && p.action==task.op && !p.arrived) return true;
		[[fallthrough]];
	case 0x05C2: case 0x0823:
	case 0x05C4: case 0x0677: case 0x0A1D:
	case 0x070A: case 0x09A0:
	case 0x0804: case 0x0829: case 0x088A: case 0x0605: case 0x0812:
		if (pendingAnim(r.actor) || socialPending(r.actor,task.op)) return true;
		[[fallthrough]];
	case 0x06E3: case 0x0A1A:
		return m_host->animationCommand(r.actor, 0x062E, nullptr, task.op) == 1;
	case 0x08A0:
		for (const auto& p : m_spots) if (p.map() && p.actor == r.actor) return !p.arrived || p.action;
		return false;
	case 0x074C: {
		const auto* p = spot(a[0].i);
		return p && p->actor == r.actor && !p->arrived;
	}
	case 0x072A: case 0x072B:
	case 0x05CA: case 0x05CB: case 0x05CD: case 0x0633: return m_host->passengerBusy(r.actor);
	case 0x05DE: case 0x05D9: case 0x05DA: case 0x05DB: case 0x05DC: case 0x0751:
	case 0x06E4: case 0x0772: case 0x0850: case 0x0859: case 0x0A2E:
	case 0x06A8:
	case 0x0634: case 0x0637: case 0x0667: case 0x0672: case 0x06C2:
	case 0x0713: case 0x074D: case 0x07A3: case 0x07A5:
	case 0x0635: case 0x0668:
	case 0x06C7: case 0x05C9: case 0x05D2: case 0x05DD:
	case 0x06E1:
	case 0x05CF:
	case 0x0639: case 0x06BA:
	case 0x05D1: return m_host->walkActive(r.actor, task.op);
	case 0x05E2: return !m_host->isCharDead(a[0].i);
	case 0x05D3: case 0x05F5: case 0x0603: {
		if (task.op != 0x0603 && a[4].i >= 0 && elapsed >= (uint32_t)a[4].i) {
			m_host->taskClear(r.actor);
			return false;
		}
		return m_host->walkActive(r.actor,task.op);
	}
	default: return false;
	}
}

// CPedAttractorManager. One reservation per spot and one spot per actor.
Vm::Attractor* Vm::spot(int h) {
	return h > 0 && h <= 16 && m_spots[h-1].used && !m_spots[h-1].map() ? &m_spots[h-1] : nullptr;
}

void Vm::clearSpot(Attractor& a) {
	if (spot(m_restaurant.attractor)==&a) m_restaurant.attractor=0;
	if (a.seq && !--a.seq->parents && !a.seq->handle) clearSequence(a.seq);
	if (a.actor && m_host && a.action) m_host->stopSocialClip(a.actor,a.action);
	if (a.actor && m_host && ((!a.arrived && m_host->walkActive(a.actor,0x074C)) || (a.arrived && !a.seq && !a.action)))
		m_host->taskClear(a.actor);
	a = {};
}

void Vm::leaveAttractor(int actor) {
	if (actor<=0) return;
	for (auto& a : m_spots) if (a.actor == actor) {
		if (a.map()) { a = {}; continue; }
		a.action=0;
		a.first=0;
		a.actor = 0;
		a.arrived = false;
	}
}

bool Vm::atSpot(int actor, const Attractor& a) {
	float x,y,z;
	if (!m_host || actor <= 0 || actor != a.actor || !m_host->doesCharExist(actor) || m_host->charInAnyCar(actor) || a.area != m_host->charArea(actor) ||
	    m_host->isCharDead(actor) || !m_host->getCharPos(actor,x,y,z)) return false;
	x -= a.x; y -= a.y;
	// Allow the last locomotion step to settle after a body clip takes over.
	const float radius=a.radius+(a.arrived && a.furniture ? .25f : 0.f);
	if (x*x+y*y>radius*radius || fabsf(z-a.z)>1.5f) return false;
	const float from[]={x+a.x,y+a.y,z+1.f},to[]={a.x,a.y,a.z+1.f};
	return (x==0 && y==0) || m_host->clearSight(from,to,Sight::Buildings);
}

bool Vm::useAttractor(int actor, Attractor& a, bool there) {
	if (actor <= 0 || (a.actor && a.actor != actor) || !m_host->doesCharExist(actor) ||
	    m_host->isCharDead(actor) || m_host->charInAnyCar(actor) || a.area != m_host->charArea(actor)) return false;
	const unsigned type = m_host->actorType(actor);
	if (!there && a.types && (type >= 32 || !(a.types & (1u<<type)))) return false;
	if (a.actor==actor && atSpot(actor,a)) return true;
	leaveAttractor(actor);
	a.actor = actor;
	if (!there && !atSpot(actor,a)) m_host->taskWalk(actor,a.x,a.y,a.z,4,0x074C,-1);
	return true;
}

void Vm::playActivity(int actor,int op,int duration) {
	if (op==0x05C7) m_host->playAnimation(actor,{"ATM","ped",op,-1,8,false,true,true,false,false,false});
	else m_host->playAnimation(actor,{"SEAT_down","ped",op,duration,8,false,true,true,false,false,false});
}

// The host stops walking within 0.4 m of the goal.
static float activityOffset(int task) { return task==0x06B0 ? .42f : .65f; }

// Use the front edge of the placement. Seated actors face away from the backrest.
bool Vm::visitFurniture(int actor,int model,const ObjectPose& pose,int duration,const char* name) {
	const bool seat=model==1256 || model==1280 || model==1368;
	const float offset=activityOffset(seat ? 0x06B0 : 0x05C7);
	const float x=pose.pos[0]-offset*pose.basis[1][0], y=pose.pos[1]-offset*pose.basis[1][1];
	const int area=m_host->charArea(actor);
	if (area!=m_host->objectArea()) return false;
	Attractor* free=nullptr;
	for (auto& a:m_spots) {
		if (!a.used && !free) free=&a;
		if (a.furniture==model && a.area==area && fabsf(x-a.x)<.1f && fabsf(y-a.y)<.1f &&
		    fabsf(pose.pos[2]-a.z)<1.5f) return false;
	}
	if (!free) return false;
	auto& a=*free;
	a={};
	a.used=true;
	a.furniture=model;
	a.action=seat ? 0x06B0 : 0x05C7;
	a.duration=duration;
	a.area=area;
	a.x=x; a.y=y;
	a.z=m_host->getGroundZ(x,y,pose.pos[2]);
	if (!isfinite(a.z) || fabsf(a.z-pose.pos[2])>1.5f) a.z=pose.pos[2];
	a.heading=fmodf(pose.heading+(seat ? 540.f : 360.f),360.f);
	a.radius=.48f;
	strncpy(a.name,name,sizeof a.name-1);
	if (useAttractor(actor,a,false)) return true;
	a={};
	return false;
}

void Vm::releaseVisitor() {
	const int actor=m_visitor;
	if (!actor) return;
	m_visitor=0;
	m_visitDeadline=m_timeMs+8000;
	for (auto& a:m_spots) if (a.furniture && a.actor==actor) clearSpot(a);
	if (m_host && m_host->doesCharExist(actor)) m_host->releaseChar(actor);
}

void Vm::streetVisits() {
	if (!m_visitor && (int32_t)(m_timeMs-m_visitDeadline)<0) return;
	if (!m_visitor) m_visitDeadline=m_timeMs+2000;
	if (m_missionRunning || !m_host->ambientEvents() || !m_host->allowMapBrains() ||
	    !m_host->playerControlOn() || m_host->objectArea() || m_host->isPlayerDead()) {
		releaseVisitor();
		return;
	}
	float x,y,z;
	m_host->getPlayerPos(x,y,z);
	if (m_visitor) {
		for (const auto& a:m_spots) if (a.furniture && a.actor==m_visitor) {
			const float dx=x-a.x,dy=y-a.y,d=dx*dx+dy*dy;
			if (d>2.25f && d<900 && (int32_t)(m_timeMs-m_visitDeadline)<0) return;
		}
		releaseVisitor();
		return;
	}
	ObjectPose pose{};
	const int model=m_host->streetFurniture(0,0,x,y,z,20,pose);
	if (!model) return;
	const float dx=x-pose.pos[0],dy=y-pose.pos[1];
	if (dx*dx+dy*dy<6.25f) return;
	const int actor=m_host->nearestIdlePed(pose.pos[0],pose.pos[1],pose.pos[2],6);
	if (actor<=1) return;
	const int type=m_host->actorType(actor);
	if ((type==4 || type==5) && visitFurniture(actor,model,pose,5000,model<2900 ? "BENCH" : "ATM")) {
		m_visitor=actor;
		m_visitDeadline=m_timeMs+15000;
	} else m_host->releaseChar(actor);
}

// Bind one named point to a live object or a loaded placement.
// actor == 0 performs a read-only lookup.
int Vm::mapUser(const MapPoint& p, int actor) {
	if (!m_host || !(p.radius>0) || !isfinite(p.radius) || !isfinite(p.x) || !isfinite(p.y) || !isfinite(p.z)) return 0;
	auto& pool = m_host->objects;
	const int area = actor ? m_host->charArea(actor) : m_host->objectArea();
	float best = p.radius*p.radius;
	int owner = 0;
	for (int i=0; i<ObjectPool::Capacity; ++i) {
		const auto& o = pool.slots[i];
		if (!o.used || !o.visible || !o.health || o.removal || o.attractorsDisabled ||
		    o.model != p.model || (o.area != area && o.area != 13)) continue;
		const float x=o.pos[0]-p.x, y=o.pos[1]-p.y, z=o.pos[2]-p.z;
		const float d=x*x+y*y+z*z;
		if (d <= best) { best=d; owner=i+1; }
	}
	const int task=!strcmp(p.name,"ATM") ? 0x05C7 :
	               (!strcmp(p.name,"BENCH") || !strcmp(p.name,"SEAT")) ? 0x06B0 : 0;
	ObjectPose pose{};
	const int model=task && p.model && area==m_host->objectArea() ?
	    m_host->streetFurniture(p.model,task,p.x,p.y,p.z,p.radius,pose) : 0;
	if (model) {
		const float dx=pose.pos[0]-p.x,dy=pose.pos[1]-p.y,dz=pose.pos[2]-p.z;
		if (!owner || dx*dx+dy*dy+dz*dz<best) {
			if (actor) visitFurniture(actor,model,pose,5000,p.name);
			const float offset=activityOffset(task);
			for (const auto& a:m_spots) if (a.furniture==model && a.area==area && a.arrived &&
			    !strcmp(a.name,p.name) && fabsf(a.x-pose.pos[0]+offset*pose.basis[1][0])<.1f &&
			    fabsf(a.y-pose.pos[1]+offset*pose.basis[1][1])<.1f && fabsf(a.z-pose.pos[2])<1.5f &&
			    atSpot(a.actor,a)) return a.actor;
			return 0;
		}
	}
	if (!owner) return 0;
	for (const auto& a : m_spots) if (a.object == owner)
		return !strcmp(a.name,p.name) && a.arrived && atSpot(a.actor,a) ? a.actor : 0;
	if (!actor) return 0;
	const auto& o=pool.slots[owner-1];
	for (auto& a : m_spots) if (!a.used) {
		a = {};
		a.used = true;
		a.object = (uint8_t)owner;
		memcpy(a.name,p.name,sizeof a.name);
		a.x=o.pos[0]; a.y=o.pos[1]; a.z=o.pos[2];
		a.radius=1.5f; a.area=area; a.heading=o.heading;
		if (!useAttractor(actor,a,false)) a={};
		break;
	}
	return 0;
}

void Vm::advanceSpots() {
	for (auto& a : m_spots) {
		const int actor = a.actor;
		if (!actor) continue;
		if (a.object) {
			const auto* o=m_host->objects.get(a.object);
			if (!o || !o->health || o->removal || !o->visible || o->attractorsDisabled ||
			    (o->area != a.area && o->area != 13) || !m_host->doesCharExist(actor)) {
				clearSpot(a);
				continue;
			}
			if (actor!=events.customer) {
				const bool moved=fabsf(a.x-o->pos[0])>.25f || fabsf(a.y-o->pos[1])>.25f || fabsf(a.z-o->pos[2])>.25f;
				if (moved) {
					a.x=o->pos[0]; a.y=o->pos[1]; a.z=o->pos[2];
					if (!a.arrived && m_host->walkActive(actor,0x074C)) m_host->taskWalk(actor,a.x,a.y,a.z,4,0x074C,-1);
				}
				a.heading=o->heading;
			}
		}
		if (!atSpot(actor,a)) {
			if (a.arrived || !m_host->doesCharExist(actor) || m_host->isCharDead(actor) ||
			    m_host->charInAnyCar(actor) || m_host->charArea(actor)!=a.area || !m_host->walkActive(actor,0x074C)) {
				if (a.map()) clearSpot(a);
				else leaveAttractor(actor);
			}
			continue;
		}
		if (a.arrived) {
			if (a.action && m_host->animationCommand(actor,0x062E,nullptr,a.action)!=1) leaveAttractor(actor);
			continue;
		}
		a.arrived = true;
		m_host->setCharHeading(actor,a.heading);
		if (a.action) playActivity(actor,a.action,a.duration);
		else if (a.seq && a.seq->count) runSequence(actor,{a.seq,a.first,a.first,(uint8_t)(a.seq->count-1)},AttractorStage);
		else m_host->taskStand(actor,-1);
	}
}

int Vm::startMapScript(const WorldEvents::Brain& binding, const ObjectPose& pose, int& owner) {
	if (!loadStreamedScript(binding.id)) return -1;
	const int slot=findStreamSlot(binding.id);
	if (slot<0) return -1;
	const auto& code=m_streamSlots[slot];
	// Script IDs can differ in modified archives. Verify SCRIPT_NAME first.
	const bool cart=binding.id==Thread::FoodVendor;
	const bool gate=binding.id==Thread::Gates;
	const char* name=gate ? "GATEOS\0" : cart ? "FODVEND" : "VENDING";
	if (code.size!=(gate ? 1008u : cart ? 1187u : 1676u) || memcmp(code.data,"\xa4\x03\x09",3) || memcmp(code.data+3,name,8)) return -1;

	const int h=m_host->createObject(binding.model,pose.pos[0],pose.pos[1],pose.pos[2]);
	if (!h) return -1;
	entityRemoved(Parent::Object,h);
	auto& o=*m_host->objects.get(h);
	static_cast<ObjectPose&>(o)=pose;
	o.mapOwner=true;
	o.breakable=false;
	o.collision=gate;
	const int tid=allocateThread(0,0,name,false,(int8_t)slot);
	if (tid<0) {
		m_host->deleteObject(h);
		return -1;
	}
	owner=h;
	auto& thread=m_threads[tid];
	thread.locals[0].i=h;
	thread.mapScript=gate ? Thread::Gates : cart ? Thread::FoodVendor : Thread::Vending;
	mapGlobal(thread,12)->i=1; // $PLAYER_ACTOR
	return tid;
}

bool Vm::usingMapAttractor(int actor) {
	if (!m_host || actor<=0) return false;
	for (const auto& a:m_spots) if (a.map() && a.actor==actor && a.arrived) {
		if (a.furniture) return atSpot(actor,a);
		const auto* o=m_host->objects.get(a.object);
		return o && o->visible && o->health && !o->removal && !o->attractorsDisabled &&
		       (o->area==a.area || o->area==13) && atSpot(actor,a);
	}
	return false;
}

void Vm::releaseCustomer() {
	const int actor=events.customer;
	if (!actor) return;
	events.customer=0;
	events.nextCustomer=m_timeMs+15000;
	for (auto& a:m_spots) if (a.object && a.actor==actor) clearSpot(a);
	if (m_host && m_host->doesCharExist(actor)) m_host->releaseChar(actor);
}

// Borrow one idle passer-by for a short visit. Give the player immediate priority.
void Vm::advanceCustomer() {
	auto& e=events;
	if (e.brainThread<0 || !m_threads[e.brainThread].mapScript ||
	    (e.script!=Thread::Vending && e.script!=Thread::FoodVendor)) return;
	const auto* o=m_host->objects.get(e.owner);
	if (!o) return;
	float x,y,z;
	m_host->getPlayerPos(x,y,z);
	x-=o->pos[0]; y-=o->pos[1]; z-=o->pos[2];
	const float d=x*x+y*y+z*z;
	if (d<6.25f || d>225 || o->attractorsDisabled || !o->visible || !m_rules.controls.enterExit) {
		releaseCustomer();
		return;
	}
	if (e.customer) {
		if (int32_t(m_timeMs-e.nextCustomer)>=0 ||
		    (!usingMapAttractor(e.customer) && !m_host->walkActive(e.customer,0x074C))) releaseCustomer();
		return;
	}
	if (int32_t(m_timeMs-e.nextCustomer)<0) return;
	e.nextCustomer=m_timeMs+2000;
	for (const auto& a:m_spots) if (a.object==e.owner) return;
	for (auto& a:m_spots) if (!a.used) {
		const float px=o->pos[0]-o->basis[1][0],py=o->pos[1]-o->basis[1][1];
		const int actor=m_host->nearestIdlePed(px,py,o->pos[2],6.f);
		if (!actor) return;
		a={};
		a.used=true;
		a.object=e.owner;
		a.x=px; a.y=py; a.z=o->pos[2];
		a.heading=o->heading; a.area=o->area; a.radius=.8f;
		strcpy(a.name,e.script==Thread::Vending ? "VENDING" : "FODVEND");
		if (!useAttractor(actor,a,false)) { a={}; m_host->releaseChar(actor); return; }
		e.customer=actor;
		e.nextCustomer=m_timeMs+8000;
		return;
	}
}

void Vm::finishBrain() {
	releaseCustomer();
	auto& e = events;
	if (e.brainThread < 0) return;
	if (e.pairThread>=0) {
		auto& pair=m_threads[e.pairThread];
		pair.active=false;
		releaseLocals(pair);
		e.pairThread=-1;
		if (e.pairOwner && m_host) {
			const int h=e.pairOwner;
			e.pairOwner=0;
			entityRemoved(Parent::Object,h);
			m_host->deleteObject(h);
		}
	}
	auto& thread = m_threads[e.brainThread];
	if (thread.mapScript && m_host) {
		if (thread.mapScript==Thread::FoodVendor) {
			const int actor=thread.locals[2].i;
			thread.locals[2].i=0;
			if (actor && m_host->doesCharExist(actor)) m_host->deleteChar(actor);
		}
		// The script handles ordinary exits. A mission or unloaded sector can
		// interrupt it before its cleanup branch gets a chance to execute.
		if (thread.mapScript==Thread::Vending && thread.locals[1].i>=2) {
			m_rules.controls.enterExit=true;
			if (eqNoCase(m_hud.help.key,"SLOT_04") || eqNoCase(m_hud.help.key,"SLOT_05")) m_hud.help={};
			clearVoice(4);
		}
		if (thread.mapScript==Thread::Vending && thread.locals[1].i==3) {
			cancelRun(1);
			const int item=thread.locals[3].i;
			if (auto* o=m_host->objects.get(item); o && o->model==-172 && !o->released) {
				entityRemoved(Parent::Object,item);
				m_host->deleteObject(item);
			}
		}
		if (thread.mapScript!=Thread::Gates && thread.locals[1].i>0) m_host->removeAnimation("VENDING");
		if (e.owner) {
			const int h=e.owner;
			entityRemoved(Parent::Object,h);
			m_host->deleteObject(h);
		}
	}
	thread.active = false;
	releaseLocals(thread);
	e.brainThread = -1;
	if (e.owner && !e.object && m_host) m_host->releaseChar(e.owner);
	e.owner = 0;
	if (e.borrowed) unloadStreamedScript(e.script);
	e.script=-1;
	e.nextBrain = m_timeMs+5000;
}

bool Vm::gangZoneAllowed(const char* key) const {
	if (!key || !*key) return false;
	const auto& war=m_rules.war;
	if (*war.trainingZone) return eqNoCase(key,war.trainingZone);
	return !war.count || (m_host && war.contains(m_host->gangZoneIndex(key)));
}

// CGangWars::RegisterKillByPlayer. Only rival casualties in the same turf
// contribute to one attempt. The DS population supplies the local opponents.
bool Vm::gangCasualty(int gang,float x,float y,float z) {
	if ((gang!=0 && gang!=2) || !canStartGangWar() || !m_host ||
	    m_host->getArea() || m_host->isPlayerDead()) return false;
	auto& war=m_rules.war;
	char label[9]{};
	m_host->zoneName(x,y,z,true,label);
	if (!gangZoneAllowed(label)) return false;
	const auto* zone=m_host->scriptZone(label);
	if (!zone || !zone->gang[gang] || zone->gang[1]>zone->gang[0]+zone->gang[2]) return false;
	auto& e=war.local;
	const bool same=e.gang==gang && eqNoCase(label,e.label);
	if (war.active()) return same;
	if (!same || m_timeMs-e.started>=30000) {
		e={};
		memcpy(e.label,label,sizeof label);
		e.gang=(uint8_t)gang;
		e.started=m_timeMs;
	}
	if (++e.casualties==3) {
		e.phase=GangWar::Provoked;
		e.x=x; e.y=y;
		e.started=e.lastContact=m_timeMs;
		e.nextCheck=m_timeMs+3000;
		if (!war.training) m_host->gangNotice("Gang war started");
	}
	return true;
}

void Vm::advanceGangWar() {
	auto& war=m_rules.war;
	auto& e=war.local;
	if (!m_host || !canStartGangWar()) { e={}; return; }
	// Local counterattacks only. Never take a distant district away while
	// the player is elsewhere, in an interior or occupied by a mission.
	if (!e.casualties) {
		if (war.training || (int32_t)(m_timeMs-war.defenseCheck)<0) return;
		war.defenseCheck=m_timeMs+5000;
		if (!m_host->gangDefense() || m_host->getArea() || m_host->isPlayerDead() || m_host->arrested(1)) return;
		float x,y,z;
		m_host->getPlayerPos(x,y,z);
		char label[9]{};
		m_host->zoneName(x,y,z,true,label);
		const auto* zone=gangZoneAllowed(label) ? m_host->scriptZone(label) : nullptr;
		if (!zone || !zone->capturedFrom || !zone->grove()) return;
		e.defending=true;
		e.gang=zone->capturedFrom==2 ? 2 : 0;
		memcpy(e.label,label,sizeof label);
		e.casualties=3;
		e.phase=GangWar::Provoked;
		e.x=x; e.y=y; e.started=e.lastContact=m_timeMs;
		e.nextCheck=m_timeMs+5000;
		war.defenseCheck=m_timeMs+180000;
		m_host->gangNotice("Defend your turf!");
		return;
	}
	if (!war.active() && m_timeMs-e.started>=30000) { e={}; return; }
	if (!war.active() || (int32_t)(m_timeMs-e.nextCheck)<0) return;
	e.nextCheck=m_timeMs+500;
	float x,y,z;
	m_host->getPlayerPos(x,y,z);
	x-=e.x; y-=e.y;
	const bool lost=m_host->isPlayerDead() || m_host->arrested(1) || m_host->getArea() ||
	                x*x+y*y>100.f*100.f || m_timeMs-e.started>=180000;
	if (lost || e.defeated>=e.wave) {
		if (!lost && e.wave<3) {
			++e.wave;
			e.defeated=0;
			e.phase=GangWar::Provoked;
			e.lastContact=m_timeMs;
			e.nextCheck=m_timeMs+3000;
			return;
		}
		auto* zone=m_host->scriptZone(e.label);
		if (!war.training && zone) {
			if (!lost && !e.defending) zone->capture(e.gang);
			if (lost && e.defending && zone->capturedFrom) {
				zone->capturedFrom=0;
				zone->gang[1]=0;
				zone->gang[e.gang]=25;
			}
			war.defenseCheck=m_timeMs+180000;
			m_host->refreshPopulation(false);
			m_host->gangNotice(lost ? (e.defending ? "Territory lost" : "Gang war lost") :
			                   (e.defending ? "Territory defended" : "Territory gained"));
		}
		e={};
		return;
	}
	if (m_host->gangOpposition(e.gang,e.x,e.y)) {
		if (e.phase!=GangWar::Fighting && !war.training)
			m_host->gangNotice(e.wave==1 ? "Wave 1 / 3" : e.wave==2 ? "Wave 2 / 3" : "Final wave");
		e.phase=GangWar::Fighting;
		e.lastContact=m_timeMs;
	} else if (m_timeMs-e.lastContact>=(e.phase==GangWar::Fighting ? 5000u : 12000u)) {
		// A missing path/model or a despawn cannot win or lose territory.
		if (!war.training) m_host->gangNotice("Gang war ended");
		e={};
	}
}

// CARPARK1 runs one block per deck. Keep its generators separate from
// mission vehicles and never run the script's general area clear.
void Vm::advanceParking(bool enabled) {
	auto& e=events;
	int level=-1;
	if (enabled && e.indexed && !m_missionRunning && !m_host->objectArea() && m_host->allowMapBrains()) {
		if (int32_t(m_timeMs-e.nextParking)<0) return;
		e.nextParking=m_timeMs+500;
		float x,y,z;
		m_host->getPlayerPos(x,y,z);
		if (x>=2037.568f && x<=2119.283f && y>=2366.152f && y<=2472.418f) {
			static constexpr float decks[]={9.820f,14.117f,18.422f,22.719f,27.023f,
			                               31.320f,35.617f,39.922f,44.219f,48.523f};
			for (int i=0;i<10;++i) {
				if (i && (x<2052.432f || y>2441.002f)) break;
				if (z>=decks[i]-.6f && z<=decks[i]+3.2f) { level=i; break; }
			}
		}
	}
	if (level==e.parkingLevel) return;
	if (e.parkingLevel>=0 && m_host) m_host->clearParkedLot();
	e.parkingLevel=-1;
	if (level<0) return;
	const bool borrowed=!isStreamedScriptLoaded(Thread::CarPark);
	if (!loadStreamedScript(Thread::CarPark)) return;
	const int slot=findStreamSlot(Thread::CarPark);
	const auto& code=m_streamSlots[slot];
	uint32_t hash=2166136261u;
	if (code.size>=2778)
		for (unsigned i=0;i<2778;++i) hash=(hash^code.data[i])*16777619u;
	if (hash==0x8473c451u) {
		Thread t{};
		t.streamSlot=slot;
		t.ip=level ? 374+269*(level-1) : 171;
		t.locals=t.inlineLocals;
		t.localCount=MAX_LOCAL_VARS+MAX_TIMERS;
		t.active=true;
		t.mapScript=Thread::CarPark;
		bool traced=false;
		e.parkingLevel=level;
		for (int j=0;j<(level ? 6 : 3);++j) {
			if (stepThread(t,traced)!=0 || t.faulted) {
				m_host->clearParkedLot();
				e.parkingLevel=-1;
				break;
			}
		}
	}
	if (borrowed) unloadStreamedScript(Thread::CarPark);
}

void Vm::advanceEvents() {
	auto& e = events;
	const bool ambient=m_host->ambientEvents();
	advanceParking(ambient);
	if (!ambient) {
		if (e.brainThread >= 0) finishBrain();
		e.jumping = -1;
		return;
	}
	const bool active = m_host->playerControlOn() && !m_host->isPlayerDead();
	if (e.brainThread >= 0 && (!e.owner || !m_threads[e.brainThread].active || m_threads[e.brainThread].faulted || m_missionRunning ||
	    (e.object ? !m_host->objects.get(e.owner) : m_host->isCharDead(e.owner)))) finishBrain();
	if (e.brainThread>=0 && e.object && int32_t(m_timeMs-e.nextBrain)>=0) {
		const auto* obj=m_host->objects.get(e.owner);
		bool enabled=false;
		for (int i=0;obj && i<e.brainCount;++i) {
			const auto& b=e.brains[i];
			if (b.object && b.id==e.script && b.model==obj->model && !b.disabled) { enabled=true; break; }
		}
		if (!enabled) finishBrain();
	}
	if (e.pairThread>=0 && (!e.pairOwner || !m_threads[e.pairThread].active ||
	    m_threads[e.pairThread].faulted || !m_host->objects.get(e.pairOwner))) finishBrain();
	if (e.brainThread>=0 && m_threads[e.brainThread].mapScript) {
		const auto& t=m_threads[e.brainThread];
		const int seller=t.mapScript==Thread::FoodVendor ? t.locals[2].i : 0;
		const auto* o=m_host->objects.get(e.owner);
		if (!active || !m_host->allowMapBrains() || hasForegroundThreads() ||
		    (seller && (!m_host->doesCharExist(seller) || m_host->isCharDead(seller))) ||
		    !o || !o->mapOwner || !o->health || o->area!=m_host->objectArea()) finishBrain();
		else if (int32_t(m_timeMs-e.nextBrain)>=0) {
			e.nextBrain=m_timeMs+1000;
			if (t.mapScript==Thread::Gates) {
				ObjectPose gates[2]{};
				const auto* other=m_host->objects.get(e.pairOwner);
				if (!other || !other->health || !m_host->nearbyGates(gates) ||
				    memcmp(gates[0].pos,o->spawn,sizeof o->spawn) ||
				    memcmp(gates[1].pos,other->spawn,sizeof other->spawn)) finishBrain();
			} else {
				ObjectPose pose{};
				if (!e.shop(o->model,0) || m_host->nearbyMapShop(pose)!=o->model || memcmp(pose.pos,o->pos,sizeof pose.pos)) finishBrain();
			}
		}
	}
	if (!active) { e.jumping = -1; return; }
	advanceCustomer();
	float x,y,z;
	m_host->getPlayerPos(x,y,z);
	if (!m_host->objectArea()) {
		const int pos[3] = {WorldEvents::fixed(x),WorldEvents::fixed(y),WorldEvents::fixed(z)};
		bool air = false;
		const int vehicle = m_host->stuntVehicle(air);
		const int prize = e.updateJump(vehicle,air,pos,m_timeMs);
		if (prize > 0) {
			const int cash = m_host->getMoney();
			if (cash >= 0 && cash < 99999999) m_host->addMoney(prize > 99999999-cash ? 99999999-cash : prize);
		}
		if (e.pieceCount && m_rules.traffic.emergency && m_rules.pursuit(m_host->wantedLevel()) &&
		    (int32_t)(m_timeMs-e.nextPiece) >= 0) {
			e.nextPiece=m_timeMs+150;
			e.agePieces(m_timeMs);
			for (int i=0;i<e.pieceCount;++i) {
				auto& p=e.pieces[i];
				if (p.cooldown || !p.contains(pos[0],pos[1]) ||
				    !p.eligible(m_host->wantedLevel(),m_host->isPlayerInAnyCar())) continue;
				if (!m_host->setPiece(p)) continue;
				p.cooldown=40;
				break;
			}
		}
	} else e.jumping = -1;

	// CStreamedScripts. Keep at most one ambient owner and reserve capacity
	// for mission scripts. Pass the script handle in local 0.
	if (!e.brainCount || m_missionRunning || e.brainThread >= 0 || (int32_t)(m_timeMs-e.nextBrain)<0) return;
	if (hasForegroundThreads()) return;
	e.nextBrain = m_timeMs+1000;
	const WorldEvents::Brain* best = nullptr;
	int owner = 0;
	for (int i = 0; i < e.brainCount; ++i) {
		const auto& b = e.brains[i];
		if (!b.object || b.disabled || (best && b.priority <= best->priority)) continue;
		const auto* o = m_host->objects.closest(b.model,x,y,z,b.radius,m_host->objectArea(),false);
		if (!o || !o->health || !o->visible) continue;
		best = &b;
		owner = (int)(o-m_host->objects.slots)+1;
	}
	// GATEOS needs one instance per leaf, sharing a single script.img slot.
	// The pair is also eligible while driving. Roll back a partial allocation.
	if (!best && e.indexed && m_host->allowMapBrains()) {
		ObjectPose gates[2]{};
		if (m_host->nearbyGates(gates)) {
			const WorldEvents::Brain* binding[2]{};
			for (int i=0;i<e.brainCount;++i) {
				const auto& b=e.brains[i];
				if (b.object && !b.disabled && b.id==Thread::Gates && (b.model==-24 || b.model==-25))
					binding[-24-b.model]=&b;
			}
			if (binding[0] && binding[1]) {
				e.borrowed=!isStreamedScriptLoaded(Thread::Gates);
				e.brainThread=startMapScript(*binding[0],gates[0],e.owner);
				if (e.brainThread<0) {
					if (e.borrowed) unloadStreamedScript(Thread::Gates);
					return;
				}
				e.script=Thread::Gates;
				e.object=true;
				e.pairThread=startMapScript(*binding[1],gates[1],e.pairOwner);
				if (e.pairThread<0) { finishBrain(); return; }
				return;
			}
		}
	}
	// Only validated shop scripts may borrow other static map placements.
	ObjectPose placement{};
	bool mapShop=false;
	if (!best && e.indexed && m_host->allowMapBrains() && !m_host->isPlayerInAnyCar() &&
	    m_rules.controls.enterExit && !m_hud.help.active() && !m_voices[4].busy()) {
		const int model=m_host->nearbyMapShop(placement);
		const float dx=placement.pos[0]-x,dy=placement.pos[1]-y,dz=placement.pos[2]-z;
		best=e.shop(model,dx*dx+dy*dy+dz*dz);
		mapShop=best!=nullptr;
	}
	for (int i = 0; i < e.brainCount; ++i) {
		const auto& b = e.brains[i];
		if (b.object || (best && b.priority <= best->priority)) continue;
		const int actor = m_host->borrowPed(b.model,b.radius);
		if (!actor) continue;
		if (best && !best->object) m_host->releaseChar(owner);
		best = &b;
		mapShop=false;
		owner = actor;
	}
	if (!best) return;
	e.borrowed = !isStreamedScriptLoaded(best->id);
	const int tid=mapShop ? startMapScript(*best,placement,owner) : startStreamedScript(best->id);
	if (tid < 0) {
		if (!best->object) m_host->releaseChar(owner);
		if (e.borrowed) unloadStreamedScript(best->id);
		return;
	}
	e.brainThread = tid;
	e.script = best->id;
	e.owner = owner;
	e.object = best->object;
	m_threads[tid].locals[0].i = owner;
}

void Vm::advanceSequences() {
	// One transition per actor per tick also bounds zero-duration repeat loops.
	for (auto& r : m_runs) {
		if (!r.depth) continue;
		if (!m_host || !m_host->doesCharExist(r.actor) || m_host->isCharDead(r.actor)) {
			cancelRun(r.actor);
			continue;
		}
		if (waiting(r)) continue;
		for (;;) {
			auto& c = r.stack[r.depth - 1];
			if (c.index < c.last) ++c.index;
			else if (c.seq->repeat) c.index = c.first;
			else if (r.depth > 1) { --r.depth; continue; }
			else { cancelRun(r.actor); break; }
			startCurrent(r);
			break;
		}
	}
}

ScriptMenu* Vm::findPanel(int handle) {
	for (auto* p : m_panels) if (p && p->handle==handle) return p;
	return nullptr;
}

const ScriptMenu* Vm::activePanel() const {
	for (int i=1; i>=0; --i) if (m_panels[i] && m_panels[i]->interactive) return m_panels[i];
	return nullptr;
}

ScriptMenu* Vm::createPanel() {
	if (m_panels[1]) return nullptr;
	void* data = m_host ? m_host->allocBytes(sizeof(ScriptMenu)) : nullptr;
	const bool fromHost = data != nullptr;
#ifndef ARM9
	if (!data) data = malloc(sizeof(ScriptMenu));
#endif
	if (!data) return nullptr;
	do { ++m_panelSerial; } while (!m_panelSerial || findPanel(m_panelSerial));
	auto* p = new (data) ScriptMenu{};
	p->handle = m_panelSerial;
	p->fromHost = fromHost;
	p->selected = p->accepted = -1;
	m_panels[m_panels[0] ? 1 : 0] = p;
	return p;
}

void Vm::deletePanel(ScriptMenu* p) {
	if (!p) return;
	if (p==m_panels[0]) m_panels[0]=m_panels[1];
	m_panels[1]=nullptr;
	if (p->fromHost) m_host->freeBytes(p);
	else free(p);
}

void Vm::initClothes() {
	if (m_dressed) return;
	m_clothes.init(m_host && m_host->highFade());
	m_dressed=true;
}

// CStreamedScripts: stock BARB setup ends at SET_CHAR_HEADING. The later
// sequence, cutscene camera and menu would compete with the native Ryder route.
static constexpr const char* barberNames[]={"BARBERS","BARBER2","BARBER3"};

const Shop* Vm::barberShop() const {
	if (!m_barber.branch) return nullptr;
	for (const auto& shop:shops)
		if (eqNoCase(shop.name,barberNames[m_barber.branch-1])) return &shop;
	return nullptr;
}

// CTagManager. The VM and world renderer share IPL centres quantised to 1/8 m.
// CTagManager::UpdateNumTagged uses a strict comparison.
static constexpr int TaggedThreshold=228;
static int taggedCount(const Vm::Tags& tags) {
	int count=0;
	for (auto alpha : tags.alpha) if (alpha>TaggedThreshold) ++count;
	return count;
}
static int tagPercent(int alpha) {
	return alpha>TaggedThreshold ? 100 : alpha*100/(TaggedThreshold+1);
}

int Vm::tagProgress(float x,float y,float z) const {
	for (unsigned i=0;i<sizeof m_tags.alpha;i++) {
		const auto& p=tagXYZ8[i];
		if (fabsf(x-p[0]*.125f)<.1f && fabsf(y-p[1]*.125f)<.1f && fabsf(z-p[2]*.125f)<.1f)
			return tagPercent(m_tags.alpha[i]);
	}
	return 0;
}

int Vm::sprayTag(const float* origin,const float* direction,float depth) {
	// Clip against the first solid surface. Allow for the origin of a tag
	// being just behind its supporting wall.
	float best=fminf(4.f,depth+.18f);
	int index=-1;
	for (unsigned i=0;i<sizeof m_tags.alpha;i++) {
		const auto& p=tagXYZ8[i];
		const float x=p[0]*.125f-origin[0],y=p[1]*.125f-origin[1],z=p[2]*.125f-origin[2];
		const float d=x*direction[0]+y*direction[1]+z*direction[2];
		if (d<=0 || d>best || x*x+y*y+z*z-d*d>1.f) continue;
		best=d;
		index=i;
	}
	if (index<0) return 0;
	auto& value=m_tags.alpha[index];
	// CWorld::SprayPaintWorld, one intercepted spray.
	const bool incomplete=value<=TaggedThreshold;
	value=value>247 ? 255 : value+8;
	// CTagManager::SetAlpha only announces the threshold crossing.
	if (incomplete && value>TaggedThreshold && !m_rules.scriptWidescreen) {
		const int count=taggedCount(m_tags);
		constexpr int total=sizeof m_tags.alpha;
		if (count==total) m_hud.small.set("TAG_ALL",5000,0);
		else m_hud.small.set("TAG_ONE",5000,0,2,count,total);
	}
	return tagPercent(value);
}

static bool ryderVisit(const Vm& vm) {
	for (int i=0;i<MAX_THREADS;i++) {
		const auto* t=vm.thread(i);
		if (t->active && t->isMission && t->baseIp==vm.missionOffset(12) && eqNoCase(t->name,"intro2")) return true;
	}
	return false;
}

void Vm::enterBarber(int branch) {
	if (branch==m_barber.branch) return;
	leaveBarber();
	if (branch<1 || branch>3 || !m_host) return;
	if ((m_missionRunning || hasForegroundThreads()) && (branch!=1 || !ryderVisit(*this))) return;
	finishBrain();
	// Keep the native Ryder service available if streaming runs out of RAM.
	m_barber.branch=branch;
	if (!barberShop() || !loadStreamedScript(Thread::Barber)) return;
	const int slot=findStreamSlot(Thread::Barber);
	const auto& code=m_streamSlots[slot];
	// The private globals and the handoff are specific to this setup prefix.
	uint32_t hash=2166136261u;
	if (code.size>=1858)
		for (unsigned i=0;i<1858;++i) hash=(hash^code.data[i])*16777619u;
	if (hash==0x31574801u) // PC 1.0 BARB, including SCRIPT_NAME padding
		m_barber.thread=allocateThread(0,0,"barb",false,slot,(39220-38916)/4+1);
	if (m_barber.thread<0) { unloadStreamedScript(Thread::Barber); return; }
	auto& t=m_threads[m_barber.thread];
	t.mapScript=Thread::Barber;
	memcpy(mapGlobal(t,2824),barberNames[branch-1],8);
	m_barberDeadline=m_timeMs+5000;
}

void Vm::leaveBarber() {
	if (!m_barber.branch) return;
	if (m_barber.thread>=0) {
		auto& t=m_threads[m_barber.thread];
		t.active=false;
		releaseLocals(t);
		unloadStreamedScript(Thread::Barber);
	}
	const int actor=m_barber.actor;
	m_barber={};
	if (actor && m_host) m_host->deleteChar(actor);
}

const ShopItem* Vm::haircutItem(bool fade) const {
	const auto* shop=barberShop();
	if (!shop) return nullptr;
	const auto key=Clothes::key(fade ? "highfade" : "player_face");
	for (int i=0;i<shop->count;++i) {
		const auto& item=shopItems[shopStock[shop->start+i]];
		if (item.kind==ShopItem::Hair && item.id==key) return &item;
	}
	return nullptr;
}

int Vm::haircutPrice(bool fade) const {
	const auto* item=haircutItem(fade);
	return item ? priceOf(*item) : -1;
}

bool Vm::haircut(bool fade, bool ryder) {
	if (!m_host || m_barber.served || (m_missionRunning && (!ryder || !ryderVisit(*this)))) return false;
	if (ryder && (!fade || m_barber.branch!=1)) return false;
	if (!ryder && (!m_barber.actor || m_host->isCharDead(m_barber.actor))) return false;
	const auto* item=haircutItem(fade);
	if (!item) return false;
	if (fade!=m_host->highFade()) {
		const bool broke=m_host->getMoney()<priceOf(*item);
		if (broke && !ryder) return false;
		if (!buyItem(*item,broke)) return false;
	} else if (!ryder) return false;
	m_barber.served=true;
	return true;
}

const Shop* Vm::shopByName(const char* name) {
	char lower[12];
	copyLowerName(lower,name);
	for (const auto& shop:shops) if (!strcmp(lower,shop.name)) return &shop;
	return nullptr;
}

const ShopItem* Vm::stockAt(const Shop* shop,unsigned index) {
	return shop && index<shop->count ? &shopItems[shopStock[shop->start+index]] : nullptr;
}

int Vm::workshopParts(int branch,int model,const ShopItem** out,int capacity) {
	if (model<400 || model>611 || modOffsets[model-400]==modOffsets[model-399]) return 0;
	int required=1;
	switch (model) {
	case 534: case 535: case 536: case 567: case 575: case 576: required=2; break;
	case 558: case 559: case 560: case 561: case 562: case 565: required=3; break;
	}
	if (branch!=required) return 0;
	const auto* shop=shopByName(branch==1 ? "CARMOD1" : branch==2 ? "CARMOD2" : "CARMOD3");
	int count=0;
	for (int i=0;shop && i<shop->count && count<capacity;++i) {
		const auto* item=stockAt(shop,i);
		const int id=item->id;
		if (item->kind!=ShopItem::Upgrade || availableUpgrade(model,partSlot(id-999),id)<0) continue;
		bool duplicate=false;
		for (int j=0;j<count;++j) if (out[j]->id==item->id) duplicate=true;
		if (!duplicate) out[count++]=item;
	}
	return count;
}

bool Vm::payWorkshop(const ShopItem* item,int price) {
	if (!m_host || price<0 || m_host->getMoney()<price) return false;
	if (item) {
		if (item->kind!=ShopItem::Upgrade || price!=priceOf(*item)) return false;
		const unsigned index=item-shopItems;
		m_bought[index/8]|=1u<<(index%8);
	}
	m_host->addMoney(-price);
	if (price) m_host->setFloatStat(16,m_host->getFloatStat(16)+price);
	return true;
}

// CShopping. The ID belongs to the currently loaded shop, not the row number.
const ShopItem* Vm::shopItem(uint32_t id) const {
	if (m_shop) for (int i=0; i<m_shop->count; ++i) {
		const auto& item=shopItems[shopStock[m_shop->start+i]];
		if (item.id==id) return &item;
	}
	if (m_prices) for (int i=0;i<m_prices->count;++i) {
		const auto& item=shopItems[m_prices->start+i];
		if (item.id==id) return &item;
	}
	return nullptr;
}

int Vm::priceOf(const ShopItem& item) const {
	for (const auto& change:m_pricesChanged) if (change.id==item.id) return change.price;
	return item.price;
}

bool Vm::buyItem(const ShopItem& item, bool sponsored) {
	const int price=sponsored ? 0 : priceOf(item);
	if (!m_host || m_host->getMoney()<price) return false;
	auto addStat=[&](int stat, int delta) {
		if (delta) m_host->setFloatStat(stat,fmaxf(0,m_host->getFloatStat(stat)+delta));
	};
	// STAT013 ... STAT031 are the category spending counters in american.gxt.
	int budget;
	switch (item.kind) {
	case ShopItem::Meal: case ShopItem::Calories:
		m_host->eatShopMeal(item.extra,item.kind==ShopItem::Calories);
		budget=20;
		break;
	case ShopItem::Wear: case ShopItem::Hair: case ShopItem::Tattoo: {
		const unsigned part=item.extra;
		if (part>=18) return false;
		initClothes();
		m_clothes.parts[part]={item.id,item.kind==ShopItem::Tattoo ? 0u : item.model};
		m_host->buildClothes(m_clothes);
		// Replace this slot's previous bonus, including when a preview was applied.
		auto& previous=m_style[part];
		addStat(66,item.respect-previous.respect);
		addStat(64,item.respect-previous.respect);
		addStat(25,item.appeal-previous.appeal);
		previous={item.respect,item.appeal};
		budget=item.kind==ShopItem::Hair ? 31 : item.kind==ShopItem::Tattoo ? 30 : 14;
		break;
	}
	case ShopItem::Upgrade:
		if (fitUpgrade(m_host->getPlayerCarHandle(),int(item.id))<0) return false;
		budget=16;
		break;
	case ShopItem::Inventory:
		if (!m_host->grantShopItem(item.inventory,item.extra)) return false;
		budget=13;
		break;
	case ShopItem::Armour:
		m_host->addArmour(1,100);
		budget=13;
		break;
	default: return false;
	}
	m_host->addMoney(-price);
	addStat(budget,price);
	static_assert(sizeof shopItems / sizeof *shopItems <= sizeof m_bought * 8);
	const unsigned i=&item-shopItems;
	m_bought[i>>3]|=1u<<(i&7);
	return true;
}

void Vm::clearShopping() {
	while (m_panels[0]) deletePanel(m_panels[0]);
	m_menuKeys=0;
	m_prices=nullptr;
	for (auto& change:m_pricesChanged) change={};
	m_shop=nullptr;
	memset(m_shopName,0,sizeof m_shopName);
}

void Vm::updatePanels() {
	if (!m_panels[0] || !m_host) { m_menuKeys=0; return; }
	for (auto* panel:m_panels) if (panel) panel->accepted=-1;
	auto* p = m_panels[1] && m_panels[1]->interactive ? m_panels[1] : m_panels[0];
	if (!p->interactive) return;
	int32_t x=0,y=0,rx=0,ry=0;
	m_host->readSticks(0,x,y,rx,ry);
	const uint8_t keys = (x < -64 ? 1 : x > 64 ? 2 : 0) |
	                     (y < -64 ? 4 : y > 64 ? 8 : 0) |
	                     (m_host->isButtonPressed(0,16) ? 16 : 0);
	const int pressed = keys & ~m_menuKeys;
	m_menuKeys=keys;
	if (m_ammu.panel==p->handle && (pressed & 3)) {
		ammuPage(*p,1-m_ammu.page);
		return;
	}
	const int previous=p->selected;
	int tx,ty;
	if (p->handle!=m_ammu.panel && p->handle!=m_restaurant.panel && m_host->panelTap(tx,ty)) {
		const int hit=p->hit(tx,ty);
		if (hit>=0) p->selected=p->accepted=hit;
	} else if (pressed & 4) p->move(p->grid ? -ScriptMenu::Across : -1);
	else if (pressed & 8) p->move(p->grid ? ScriptMenu::Across : 1);
	else if (p->grid && (pressed & 1)) p->move(-1);
	else if (p->grid && (pressed & 2)) p->move(1);
	if (m_ammu.panel==p->handle && previous!=p->selected) m_ammu.feedback=AmmuShop::Browse;
	if ((pressed & 16) && p->enabled(p->selected)) p->accepted=p->selected;
}

// CPlane scripted flight. Approach moving targets and circle slow ones.
float PlaneOrder::followCourse(const float* pos,const float* forward,const float* motion,float throttle) {
	const float dx=x-pos[0],dy=y-pos[1],dist=sqrtf(dx*dx+dy*dy);
	const float targetSpeed=fminf(35.f,sqrtf(motion[0]*motion[0]+motion[1]*motion[1]));
	const float spacing=18.f+targetSpeed*.6f;
	// Lead fast targets, but stay astern rather than crossing their path.
	const float nearWeight=spacing/fmaxf(spacing,dist);
	const float lead=fminf(1.5f,dist/35.f)-nearWeight*spacing/fmaxf(10.f,targetSpeed);
	x+=motion[0]*lead; y+=motion[1]*lead;
	if (dist<spacing && targetSpeed<10.f) {
		const float side=forward[0]*dy-forward[1]*dx>=0 ? 1.f : -1.f;
		const float turn=(spacing-dist)/fmaxf(1.f,dist);
		x+=side*dy*turn-dx*turn;
		y-=side*dx*turn+dy*turn;
	}
	const float catchUp=targetSpeed+(dist-spacing)*.65f;
	return fminf(throttle,fmaxf(0.f,(catchUp-10.f)/25.f));
}

bool PlaneOrder::velocity(const float* pos,const float* forward,float ground,float throttle,float dt,float* out) const {
	if (mode==None || !(dt>0) || !isfinite(x) || !isfinite(y) || !isfinite(z)) return false;
	float dx=x-pos[0],dy=y-pos[1];
	float altitude=z;
	if (mode==Heading) {
		dx=-sinf(x*DEG_TO_RAD);
		dy=cosf(x*DEG_TO_RAD);
		altitude=pos[2];
	} else if (mode==Follow) altitude=fmaxf(ground,z)+low;
	if (mode!=Follow) {
		if (low>0) altitude=fmaxf(altitude,ground+low);
		if (high>0 && high>=low) altitude=fminf(altitude,ground+high);
	}
	const float dist=sqrtf(dx*dx+dy*dy);
	if (mode==Point && dist<=3 && fabsf(altitude-pos[2])<=3) return false;
	float fx=forward[0],fy=forward[1];
	const float len=sqrtf(fx*fx+fy*fy);
	if (len>.001f) { fx/=len; fy/=len; }
	else { fx=0; fy=1; }
	if (dist>.001f) {
		dx/=dist; dy/=dist;
		const float limit=dt*.85f;
		if (fx*dx+fy*dy>=1.f-.5f*limit*limit) { fx=dx; fy=dy; }
		else {
			const float turn=fx*dy-fy*dx<0 ? -limit : limit;
			const float scale=1.f/sqrtf(1.f+turn*turn);
			const float nx=(fx-fy*turn)*scale;
			fy=(fy+fx*turn)*scale;
			fx=nx;
		}
	}
	const float speed=10.f+25.f*throttle;
	out[0]=speed*fx; out[1]=speed*fy;
	out[2]=fmaxf(-.3f*speed,fminf(altitude-pos[2],.3f*speed));
	return true;
}

void StuntStats::sample(int id,bool bike,unsigned contacts,float pitch,float roll,float speed,uint32_t ms,float px,float py) {
	using namespace vehmdl;
	constexpr unsigned left=(1u<<WHEEL_FL)|(1u<<WHEEL_RL), right=(1u<<WHEEL_FR)|(1u<<WHEEL_RR);
	constexpr unsigned front=(1u<<WHEEL_FL)|(1u<<WHEEL_FR), rear=(1u<<WHEEL_RL)|(1u<<WHEEL_RR);
	Kind kind=None;
	// Reject level bumps, airborne frames and motion below 1 m/s.
	if (id>=0 && (bike ? speed : fabsf(speed))>.02f) {
		if (bike) {
			if ((contacts&rear) && !(contacts&front) && pitch>.12f) kind=Wheelie;
			if ((contacts&front) && !(contacts&rear) && pitch<-.12f) kind=Stoppie;
		} else if ((contacts==left && roll>.12f) || (contacts==right && roll<-.12f)) kind=TwoWheels;
	}
	// Keep the readout briefly after landing. SCM conditions always reflect
	// current contact, independently of the HUD timer.
	if (vehicle!=id || ms>=showMs) { shown=None; showMs=0; }
	else showMs-=ms;
	if (kind!=None && ms) {
		auto& a=last[kind];
		const float dx=px-x, dy=py-y;
		const float expected=fabsf(speed)*.05f*ms;
		const float maxStep=.5f+expected*3;
		const float d2=dx*dx+dy*dy;
		const bool warp=id==vehicle && d2>maxStep*maxStep;
		if (active!=kind || id!=vehicle || warp) {
			a={};
			shown=None;
			showMs=0;
		}
		a.ms=ms>(uint32_t)(INT32_MAX-a.ms) ? INT32_MAX : a.ms+(int32_t)ms;
		// A pitched bike's forward velocity underestimates road distance.
		if (!warp) a.distance+=id==vehicle ? sqrtf(d2) : expected;
		if (bike && a.ms>=200) { shown=kind; showMs=1500; }
	}
	x=px; y=py;
	vehicle=id;
	active=kind;
}

void Vm::finishFrenzy(Frenzy::Status result) {
	if (!frenzy.active()) return;
	frenzy.status=result;
	if (!m_host || !Inventory::supported(frenzy.type)) return;
	const int slot=Inventory::slot(frenzy.type);
	const int current=m_host->weaponInSlot(1,slot);
	if (current && current!=frenzy.type) return; // Script replaced the temporary item.
	if (current) m_host->removeCharWeapon(1,current);
	if (frenzy.stored>0) {
		m_host->giveCharWeapon(1,frenzy.stored,frenzy.ammo);
		m_host->setCharAmmo(1,frenzy.stored,frenzy.ammo);
	}
	m_host->setCharWeapon(1,frenzy.previous);
}

void Vm::frenzyEvent(int model,int cause,bool car,bool bike) {
	if (!frenzy.active() || !frenzy.matches(model,car,bike)) return;
	if (frenzy.type>=0 && cause!=frenzy.type) return;
	if (--frenzy.remaining<=0) finishFrenzy(Frenzy::Passed);
}

void Vm::updateDescents(uint32_t ms) {
	if (!m_host) return;
	for (auto& d:descents) if (d.actor) {
		if (!m_host->doesCharExist(d.actor)) { d={}; continue; }
		if (m_host->isCharDead(d.actor) || m_host->charArea(d.actor)!=d.area || m_host->charInAnyCar(d.actor)) {
			m_host->freezeChar(d.actor,false);
			d={};
			continue;
		}
		if (d.area!=m_host->objectArea()) continue;
		// getGroundZ probes from five metres above its argument. Its fallback
		// must stay below the actor while the ground sector streams in.
		const float floor=m_host->getGroundZ(d.x,d.y,d.z-5.f);
		const float next=d.z-.003f*ms;
		const bool landed=floor>=next || next<=d.top-30.f;
		d.z=landed ? fmaxf(floor,d.top-30.f) : next;
		m_host->setCharPos(d.actor,d.x,d.y,d.z);
		if (landed) { m_host->freezeChar(d.actor,false); d={}; }
	}
}

void Vm::restoreStoryRelationships() {
	// SWEET_4 success at 0x90a01 sets Ballas -> PLAYER1 to Hate and
	// advances the Sweet strand from 4 to 5. Save files store the strand.
	m_relationships = {};
	if (globalInt(0x710) >= 5) m_relationships.change(7, 0, Attitudes::Hate, false);
}

void Vm::stopAllThreads(bool keepStyle) {
	leaveServices();
	finishFrenzy(Frenzy::Failed);
	frenzy={};
	for (auto& d:descents) {
		if (d.actor && m_host) m_host->freezeChar(d.actor,false);
		d={};
	}
	m_vehicleCheat=false;
	m_lastOddJob[0] = m_lastMission[0] = 0;
	m_saveMenuRequested = false;
	stunts={};
	memset(m_tags.alpha,0,sizeof m_tags.alpha);
	wanderMarks = {};
	effects.reset();
	if (m_host && searchlights.serial) {
		if (auto* radar=m_host->scriptRadar())
			for (auto& m:radar->slots) if (m.target==ScriptRadar::Searchlight) {
				m.target=ScriptRadar::Free;
				++radar->version;
			}
	}
	searchlights.reset();
	finishBrain();
	advanceParking(false);
	events.reset();
	for (auto& c : m_checks) c = {};
	damage = {};
	m_restarts.overrideMission = false;
	resetSequences();
	for (auto& r : m_responses) r = {};
	m_fade = {};
	m_trip = {};
	m_menuReturned=m_menuReturnPending=false;
	m_camera = {};
	m_visibility = {};
	resetDialogue();
	m_hud = {};
	m_nextBrief=m_briefCount=0;
	clearShopping();
	memset(m_bought,0,sizeof m_bought);
	modelKills={};
	resetMissionRules(keepStyle);
	memset(m_requestedMods,0,sizeof m_requestedMods);
	m_minigame = nullptr;
	memset(m_style,0,sizeof m_style);
	m_dressed = m_storedClothes = false;
	m_language = m_host ? m_host->language() : 0;
	m_allowOtherHelp = m_clockStored = false;
	m_groups = {};
	if (keepStyle) restoreStoryRelationships();
	else m_relationships = {};
	m_text.count = m_text.windowCount = 0;
	m_text.enabled = false;
	m_text.style = {};
	for (auto& d : m_decisions) d = {};
	for (Thread& t : m_threads) { t.active=false; releaseLocals(t); }
	m_nextModel = 0;
	memset(m_threads, 0, sizeof m_threads);
	m_missionRunning = false;
	m_stats.activeThreads = 0;
}

bool Vm::resetForLoad(bool hasGlobals) {
	if (!m_ready || (hasGlobals && !ensureStorage())) return false;
	stopAllThreads(false);
	memset(events.done,0,sizeof events.done);
	m_restarts = {};
	for (const StreamSlot& slot : m_streamSlots)
		if (slot.data) unloadStreamedScript(slot.scriptId);
	m_timeMs = 0;
	m_cardsLeft=0;
	m_decks=1;
	m_rng = 0x12345678u;
	m_hasMissionFlag = false;
	m_missionFlagOff = 0;
	// File-backed v4 saves store non-zero words. Missing words are zero,
	// except for the initial GOTO header belonging to the current main.scm.
	const uint32_t first = m_hdr.seg1UsedObjects ? 8u : 0u;
	if (m_globals && m_globalBytes > first) memset(m_globals + first, 0, m_globalBytes - first);
	return true;
}

void Vm::terminateByName(const char* name) {
	if (!name) return;
	if (m_barber.branch && eqNoCase(name,"barb")) leaveBarber();
	for (Thread& t : m_threads) {
		if (t.active && eqNoCase(t.name, name)) {
			if (t.isMission) m_missionRunning = false;
			t.active = false;
			releaseLocals(t);
		}
	}
}

// --- Condition & Jump Helpers -----------------------------------------------

void Vm::updateCompareFlag(Thread& t, bool state) {
	if (t.notFlag) state = !state;
	if (t.andOrState == 0) {
		t.condResult = state;
	} else if (t.andOrState >= 1 && t.andOrState <= 8) {
		t.condResult = t.condResult && state;
		t.andOrState = t.andOrState == 1 ? 0 : (uint8_t)(t.andOrState - 1);
	} else if (t.andOrState >= 21 && t.andOrState <= 28) {
		t.condResult = t.condResult || state;
		t.andOrState = t.andOrState == 21 ? 0 : (uint8_t)(t.andOrState - 1);
	}
}

void Vm::updatePc(Thread& t, int32_t target) {
	// Positive targets are absolute MAIN offsets, including calls from
	// script.img. Keep the stream slot pinned until the thread terminates.
	t.inMain = target >= 0 && t.streamSlot >= 0;
	t.ip = target >= 0 ? (uint32_t)target : t.baseIp + (0u - (uint32_t)target);
}

uint32_t Vm::nextRand() {
	m_rng = m_rng * 1664525u + 1013904223u;
	return (m_rng >> 16) & 0x7FFFu;
}

// --- Execution Loop ---------------------------------------------------------

void Host::faceCar(int car, float tx, float ty) {
	float x, y, z;
	if (getCarPos(car, x, y, z) && isfinite(tx) && isfinite(ty) && (x != tx || y != ty))
		setCarHeading(car, atan2f(x - tx, ty - y) * RAD_TO_DEG);
}

// CPhysical::AttachEntityToEntity / PositionAttachedEntity. The DS host
// supplies the full vehicle basis, including pitch and roll.
bool Searchlights::Light::mount(Host& host) {
	if (!vehicle && !bulb) return true;
	ObjectPose pose;
	if (bulb) {
		const auto* o=host.objects.get(bulb);
		const auto* base=host.objects.get(tower);
		const auto* head=host.objects.get(housing);
		if (!o || !o->health || !base || !base->health || !head || !head->health) return false;
		// Rotate the offset with the tower, independently of the moving bulb.
		pose=*base;
		for (int i=0;i<3;++i) pose.pos[i]=o->pos[i];
		area=o->area;
	} else {
		if (!host.carPose(vehicle,pose)) return false;
		area=host.vehicleArea(vehicle);
	}
	const auto component=[&](int i) {
		return pose.pos[i]+pose.basis[0][i]*offset.x+pose.basis[1][i]*offset.y+pose.basis[2][i]*offset.z;
	};
	origin={component(0),component(1),component(2)};
	return origin.valid();
}

int Searchlights::create(Host& host,int vehicle,Point start,Point aim,float nearRadius,float farRadius) {
	if (vehicle<0 || !start.valid() || !aim.valid() || !(nearRadius>=0 && nearRadius<=128) ||
	    !(farRadius>=0 && farRadius<=128)) return -1;
	for (auto& l:slots) if (!l.handle) {
		l={};
		l.vehicle=vehicle;
		l.area=host.getArea();
		l.origin=l.offset=start;
		l.aim=l.goal=aim;
		l.fraction=1;
		l.nearRadius=nearRadius;
		l.farRadius=farRadius;
		if (!l.mount(host)) return -1;
		do { ++serial; } while (!serial || get(serial));
		return l.handle=serial;
	}
	return -1;
}

void Searchlights::Light::resolve(Host& host) {
	fraction=1;
	surface=false;
	const Point axis=aim-origin;
	if (axis.dot(axis)<.0001f) return;
	if (bulb) {
		const float yaw=atan2f(-axis.x,axis.y)*RAD_TO_DEG;
		const float pitch=atan2f(axis.z,sqrtf(axis.x*axis.x+axis.y*axis.y))*RAD_TO_DEG;
		if (auto* o=host.objects.get(housing)) { o->rotate(0,0,yaw); o->dirty=true; }
		if (auto* o=host.objects.get(bulb)) { o->rotate(pitch,0,yaw); o->dirty=true; }
	}
	if ((!clip && !ground) || (area!=13 && area!=host.getArea())) return;
	normal={};
	const float t=host.beamHit(origin,aim,normal);
	if (!(t>=0 && t<=1) || normal.dot(normal)<.01f) return;
	if (clip) fraction=t;
	surface=ground && normal.z>.35f;
	if (surface) spot=origin+axis*t;
}

void Searchlights::Light::tick(Host& host,unsigned ms) {
	if (!mount(host)) { *this={}; return; }
	if (tracking!=Parent::None) {
		Point p;
		const bool found=tracking==Parent::Char ? host.getCharPos(target,p.x,p.y,p.z) :
		                                         host.getCarPos(target,p.x,p.y,p.z);
		if (!found || !p.valid()) { tracking=Parent::None; goal=aim; }
		else goal=p;
	}
	const Point delta=goal-aim;
	const float d2=delta.dot(delta), step=speed*(ms*.001f);
	if (speed<=0 || d2<=step*step) {
		aim=goal;
		if (sweeping && ms) { goal=other; other=aim; }
	} else if (ms) aim=aim+delta*(step/sqrtf(d2));
	resolve(host);
}

bool Host::carPose(int h, ObjectPose& pose) {
	if (!getCarPos(h, pose.pos[0], pose.pos[1], pose.pos[2])) return false;
	pose.rotate(0, 0, getCarHeading(h));
	return true;
}

#ifdef ARM9
extern "C" void vehHoistSwing(int32_t*,int,int,int);
extern "C" int vehHookDistance2(int,int,int);
#else
static void vehHoistSwing(int32_t* s,int dt,int spring,int damping) {
	for (int k=0;k<2;++k) {
		s[k+2]=int32_t((int64_t(s[k+2]-((int64_t(s[k])*spring)>>12))*damping)>>12);
		s[k]+=int32_t((int64_t(s[k+2])*dt)>>12);
	}
}
static int vehHookDistance2(int x,int y,int z) { return x*x+y*y+z*z; }
#endif

int Host::Hoist::distance2(float px,float py,float pz) const {
	const float dx=px-tipX(),dy=py-tipY(),dz=pz-tipZ();
	if (!(fabsf(dx)<4 && fabsf(dy)<4 && fabsf(dz)<4)) return INT32_MAX;
	return vehHookDistance2(int(dx*4096),int(dy*4096),int(dz*4096));
}

void Host::Hoist::advance(unsigned ms) {
	const float dt=(ms>100 ? 100 : ms)*.001f;
	const float dx=x-last[0],dy=y-last[1],dz=z-last[2];
	if (!ready || length<.05f || fabsf(dx)>8 || fabsf(dy)>8 || fabsf(dz)>8) {
		for (auto& v:swing) v=0;
		for (auto& v:velocity) v=0;
		vertical=length;
		ready=true;
	} else if (dt>0) {
		const float old[]={last[0]+swing[0]/4096.f,last[1]+swing[1]/4096.f,last[2]-vertical};
		swing[0]-=int(dx*4096);
		swing[1]-=int(dy*4096);
		vehHoistSwing(swing,int(dt*4096),int(9.81f*dt*4096/fmaxf(.5f,length)),int((1-.8f*dt)*4096));
		float a=swing[0]/4096.f,b=swing[1]/4096.f;
		const float limit=length*.78f;
		if (a*a+b*b>limit*limit) {
			const float scale=limit/sqrtf(a*a+b*b);
			for (int j=0;j<2;++j) swing[j]=int(swing[j]*scale);
			// Remove outward radial velocity at the swing limit.
			const float radial=(a*swing[2]+b*swing[3])/(a*a+b*b);
			if (radial>0) { swing[2]-=int(a*radial); swing[3]-=int(b*radial); }
			a=swing[0]/4096.f; b=swing[1]/4096.f;
		}
		vertical=sqrtf(fmaxf(0,length*length-a*a-b*b));
		const float next[]={tipX(),tipY(),tipZ()};
		for (int j=0;j<3;++j) velocity[j]=fmaxf(-35,fminf(35,(next[j]-old[j])/dt));
	}
	last[0]=x; last[1]=y; last[2]=z;
}

Host::Hoist* Host::hoist(Parent kind, int source, bool create) {
	if (source < 1 || (kind != Parent::Car && kind != Parent::Object)) return nullptr;
	Hoist* freeSlot = nullptr;
	for (auto& r : hoists) {
		if (r.kind == kind && r.source == source) return &r;
		if (&r != hoists && r.kind == Parent::None && !freeSlot) freeSlot = &r;
	}
	if (!create || !freeSlot || (kind == Parent::Car && carInfo(source).kind != VehicleInfo::Heli)) return nullptr;
	ObjectPose p;
	if (!parentPose(kind, source, p)) return nullptr;
	*freeSlot = {kind, Parent::None, source, 0, p.pos[0], p.pos[1], p.pos[2], 6, 0};
	return freeSlot;
}

void Host::setLiftable(Parent kind, int h, bool enabled) {
	if (h < 1 || (kind == Parent::Car ? h > CarSlots : h > ObjectPool::Capacity)) return;
	if (enabled && (kind == Parent::Car ? !doesCarExist(h) : !objects.get(h))) return;
	auto& mask = kind == Parent::Car ? liftCars : liftObjects;
	if (enabled) mask |= entity_limits::vehicleBit(h-1);
	else mask &= ~(entity_limits::vehicleBit(h-1));
}

bool Host::hasLoad(const Hoist& r) {
	const int hook = int(&r - hoists) + 1;
	if (r.load==Parent::Char) {
		const auto* m=mountFor(r.handle);
		return m && m->kind==Parent::Hook && m->handle==hook;
	}
	if (r.load == Parent::Car) {
		const auto& link = links[r.handle-1];
		return link.kind == Parent::Hook && link.parent == hook;
	}
	const auto* o = objects.get(r.handle);
	return r.load == Parent::Object && o && o->parent == Parent::Hook && o->parentHandle == hook;
}

void Host::drop(Hoist& r) {
	if (hasLoad(r)) {
		if (r.load==Parent::Char) detachChar(r.handle);
		else if (r.load==Parent::Car) {
			linked&=~(entity_limits::vehicleBit(r.handle-1));
			links[r.handle-1]={};
			releaseLinked(r.handle,r.velocity,false);
		}
		else {
			auto* o = objects.get(r.handle);
			o->detach();
			for (int j=0;j<3;++j) o->velocity[j]=r.velocity[j];
			o->dynamic = true;
		}
	}
	r.load = Parent::None;
	r.handle = 0;
	r.cooldown = 800;
}

void Host::enterCrane(int op) {
	auto& r = hoists[0];
	drop(r);
	r = {};
	if (op == 0x079F) return;
	float x,y,z;
	getPlayerPos(x,y,z);
	r = {Parent::Hook, Parent::None, op, 0, x, y+5, z+12, 10, 0};
}

void Host::tickHoists(uint32_t ms) {
	for (auto& r : hoists) {
		if (r.kind == Parent::None) continue;
		const bool crane = r.kind == Parent::Hook;
		int area = getArea();
		const float step = (ms > 100 ? 100 : ms) * .005f;
		if (crane) {
			int32_t x=0,y=0,u=0,v=0;
			readSticks(0,x,y,u,v);
			float px,py,pz;
			getPlayerPos(px,py,pz);
			r.x = fmaxf(px-24, fminf(px+24,r.x+x*step/128));
			r.y = fmaxf(py-24, fminf(py+24,r.y-y*step/128));
		} else {
			ObjectPose hookPose;
			if (!parentPose(Parent::Hook,int(&r-hoists)+1,hookPose)) { drop(r); r = {}; continue; }
			area = r.kind == Parent::Car ? vehicleArea(r.source) : objects.get(r.source)->area;
		}
		if (crane || (r.kind == Parent::Car && getPlayerCarHandle() == r.source && carInfo(r.source).model!=417)) {
			if ((craneControls & 1) && isButtonPressed(0,16)) r.length = fmaxf(.5f,r.length-step);
			if ((craneControls & 2) && isButtonPressed(0,17)) r.length = fminf(crane ? 12.f : 32.f,r.length+step);
			if ((craneControls & 4) && isButtonPressed(0,14)) { drop(r); continue; }
		}
		r.advance(ms);
		if (hasLoad(r)) continue;
		if (r.cooldown > ms) { r.cooldown -= ms; continue; }
		r.cooldown = 0;
		if (r.manual) continue;
		// Only scan handles explicitly enabled by a mission.
		int best=10240*10240;
		Parent load = Parent::None;
		int id = 0;
		ObjectPose local{};
		for (int pass=0; pass<2; ++pass) {
			const Parent kind = pass ? Parent::Object : Parent::Car;
			for (auto bits=pass ? liftObjects : liftCars; bits; bits &= bits-1) {
				const int h = entity_limits::firstVehicle(bits)+1;
				if (kind == r.kind && h == r.source) continue;
				if (pass) {
					const auto* o = objects.get(h);
					if (!o || !o->health || o->frozen || o->area != area || o->parent != Parent::None) continue;
				} else if (links[h-1].kind != Parent::None || h == getPlayerCarHandle() || vehicleArea(h) != area) continue;
				ObjectPose p;
				if (!parentPose(kind,h,p)) continue;
				const int d=r.distance2(p.pos[0],p.pos[1],p.pos[2]);
				if (d >= best || wouldCycle(kind,h,r.kind,r.source)) continue;
				best=d;
				load=kind;
				id=h;
				local.rotate(0,0,p.heading);
				local.pos[2] = pass ? -.25f : -.7f;
			}
		}
		// Script pedestrians can grab an empty hook. Never pull CJ or
		// an occupant out of a car, or override an existing attachment.
		if (load==Parent::None && !crane) {
			best=4096*4096;
			for (int actor=100;actor<116;++actor) {
				float px,py,pz;
				if (!hookActor(actor) || charArea(actor)!=area || mountFor(actor) ||
				    !getCharPos(actor,px,py,pz)) continue;
				const int d=r.distance2(px,py,pz+1.f);
				if (d>=best || wouldCycle(Parent::Char,actor,r.kind,r.source)) continue;
				best=d; id=actor; load=Parent::Char;
			}
		}
		const int hook = int(&r-hoists)+1;
		const float grip[]={0,0,-1.f};
		if ((load==Parent::Char && attachChar(id,Parent::Hook,hook,grip,0,0)) ||
		    (load == Parent::Car && linkCar(id,Parent::Hook,hook,local,false)) ||
		    (load == Parent::Object && attachObject(id,Parent::Hook,hook,local))) {
			r.load=load;
			r.handle=id;
		}
	}
}

bool Host::parentPose(Parent kind, int h, ObjectPose& pose) {
	if (kind == Parent::Hook) {
		if (h < 1 || h > int(sizeof hoists / sizeof *hoists)) return false;
		auto& r = hoists[h-1];
		if (r.kind == Parent::None) return false;
		// An SCM move and a query can occur in the same tick.
		if (r.kind == Parent::Car && !getCarPos(r.source,r.x,r.y,r.z)) return false;
		if (r.kind == Parent::Object) {
			const auto* o = objects.get(r.source);
			if (!o || !o->health) return false;
			r.x=o->pos[0]; r.y=o->pos[1]; r.z=o->pos[2];
		}
		pose = {{r.tipX(),r.tipY(),r.tipZ()},0,{{1,0,0},{0,1,0},{0,0,1}}};
		return true;
	}
	if (kind == Parent::Car) return carPose(h, pose);
	if (kind == Parent::Char) {
		if (!getCharPos(h, pose.pos[0], pose.pos[1], pose.pos[2])) return false;
		pose.rotate(0, 0, getCharHeading(h));
		return true;
	}
	const auto* p = objects.get(h);
	if (kind != Parent::Object || !p || !p->health) return false;
	pose = *p;
	return true;
}

Host::Mount* Host::mountFor(int actor) {
	if (mounted) for (auto& m : mounts) if (m.kind != Parent::None && m.actor == actor) return &m;
	return nullptr;
}

bool Host::detachChar(int actor) {
	auto* m = mountFor(actor);
	if (!m) return false;
	mounted &= ~(1u << (m - mounts));
	*m = {};
	mountChanged(actor, false);
	return true;
}

void Host::releaseMounts(Parent kind, int handle) {
	if (kind == Parent::None) {
		liftCars = liftObjects = 0;
		craneControls = 7;
	} else if (kind == Parent::Car || kind == Parent::Object) setLiftable(kind,handle,false);
	for (auto& r : hoists) {
		if (r.kind == Parent::None) continue;
		if (kind == Parent::None || (kind == r.kind && handle == r.source)) {
			drop(r);
			r = {};
		} else if (kind == r.load && handle == r.handle) drop(r);
	}
	for (auto bits=linked; bits; bits&=bits-1) {
		const int i=entity_limits::firstVehicle(bits);
		const auto& l=links[i];
		if (kind==Parent::None || (kind==Parent::Car && handle==i+1) ||
		    (kind==l.kind && handle==l.parent)) unlinkCar(i+1);
	}
	if (!mounted) return;
	for (auto& m : mounts) {
		if (m.kind == Parent::None) continue;
		if (kind == Parent::None || (kind == Parent::Char && handle == m.actor) ||
		    (kind == m.kind && m.handle == handle)) detachChar(m.actor);
	}
}

// Follow prop, vehicle and actor links before replacing an existing link.
bool Host::wouldCycle(Parent child, int id, Parent kind, int handle) {
	for (;;) {
		if (kind == Parent::Hook) {
			if (handle <= 1 || handle > int(sizeof hoists / sizeof *hoists)) return false;
			const auto& r = hoists[handle-1];
			kind = r.kind;
			handle = r.source;
		}
		if (kind == child && handle == id) return true;
		if (kind == Parent::Object) {
			const auto* o = objects.get(handle);
			if (!o) return false;
			kind = o->parent;
			handle = o->parentHandle;
		} else if (kind==Parent::Car) {
			if (handle<1 || handle>CarSlots) return false;
			const auto& l=links[handle-1];
			kind=l.kind;
			handle=l.parent;
		} else if (kind == Parent::Char) {
			const auto* m = mountFor(handle);
			if (!m) return false;
			kind = m->kind;
			handle = m->handle;
		} else return false;
	}
}

// CPed::AttachPedToEntity. The offset follows all three parent axes.
// The actor keeps an upright yaw relative to the parent.
bool Host::attachChar(int actor, Parent kind, int handle, const float* offset, int facing, float range) {
	if ((kind != Parent::Car && kind != Parent::Object && kind!=Parent::Hook) || !doesCharExist(actor) || isCharDead(actor) ||
	    facing < 0 || facing > 3 || !isfinite(range) || wouldCycle(Parent::Char, actor, kind, handle)) return false;
	for (int i = 0; i < 3; ++i) if (!isfinite(offset[i])) return false;
	ObjectPose pose;
	if (!parentPose(kind, handle, pose)) return false;
	Mount* m = mountFor(actor);
	if (!m) for (auto& slot : mounts) if (slot.kind == Parent::None) { m = &slot; break; }
	if (!m) return false;
	*m = {actor, handle, kind, {offset[0], offset[1], offset[2]}, facing * 90.f, fminf(fabsf(range), 180.f), 0, 0, false};
	mounted |= 1u << (m - mounts);
	mountChanged(actor, true);
	updateAttachments();
	return true;
}

void Host::tickMountedHeading(unsigned ms) {
	auto* m=mountFor(1);
	if (!m || !m->turning) return;
	const float delta=remainderf(m->targetTurn-m->turn,360.f);
	const float step=ms*.18f;
	if (fabsf(delta)<=step) { m->turn=m->targetTurn; m->turning=false; }
	else m->turn=remainderf(m->turn+copysignf(step,delta),360.f);
}

void Host::taskFace(int actor, int target, float x, float y) {
	float px,py,z;
	if (target && !getCharPos(target,x,y,z)) return;
	if (getCharPos(actor,px,py,z) && (x!=px || y!=py))
		turnChar(actor,atan2f(px-x,y-py)*RAD_TO_DEG);
}

void Host::turnChar(int actor, float heading) {
	auto* m = mountFor(actor);
	if (!m) { setCharHeading(actor, heading); return; }
	ObjectPose pose;
	if (!isfinite(heading) || !parentPose(m->kind, m->handle, pose)) return;
	const float delta = remainderf(heading - pose.heading - m->facing, 360.f);
	m->turning=false;
	m->turn = fmaxf(-m->range, fminf(delta, m->range));
	updateAttachments();
}

AreaBox Host::objectBox(const Object& o) {
	float bounds[]={-.5f,-.5f,-.5f,.5f,.5f,.5f};
	objectBounds(o,bounds);
	AreaBox b{};
	for (int i=0;i<3;++i) {
		b.lo[i]=b.hi[i]=o.pos[i];
		for (int j=0;j<3;++j) {
			const float scale=o.basis[j][i]*o.scale;
			const float a=bounds[j]*scale,c=bounds[j+3]*scale;
			b.lo[i]+=a<c ? a : c;
			b.hi[i]+=a<c ? c : a;
		}
	}
	return b;
}

bool Host::areaOccupied(const AreaBox& box,int mask,const Object* skip) {
	if (mask&Sight::Objects) for (const auto& o:objects.slots) {
		if (&o==skip || !o.used || !o.health || !o.collision || (o.area!=13 && o.area!=objectArea())) continue;
		if (box.intersects(objectBox(o))) return true;
	}
	if (skip && (mask&Sight::Buildings)) {
		// Cross the interior along three axes, excluding the supporting plane
		// and the object's own previous collision placement.
		float a[3],b[3];
		for (int i=0;i<3;++i) a[i]=b[i]=(box.lo[i]+box.hi[i])*.5f;
		for (int i=0;i<3;++i) {
			if (box.hi[i]-box.lo[i]<=.08f) continue;
			a[i]=box.lo[i]+.04f;
			b[i]=box.hi[i]-.04f;
			if (!clearSight(a,b,Sight::Buildings)) return true;
			a[i]=b[i]=(box.lo[i]+box.hi[i])*.5f;
		}
		mask&=~Sight::Buildings;
	}
	return worldOccupied(box,mask);
}

// Prefer contacts recorded before separation. Stationary props and script
// teleports also need a geometric query, without streaming models here.
bool Host::touchesObject(Parent kind, int h, const Object& o, int object) {
	const bool car = kind == Parent::Car;
	if (h<=0 || !o.health || !o.collision || o.removal || !contactEnabled(kind,h)) return false;
	if (car && o.ignoredCar == h) return false;
	if (!world::shareArea(o.area,car ? vehicleArea(h) : charArea(h))) return false;
	if (object && contacts::recent.hitObject(contactSlot(kind,h),object)) return true;
	float box[6]={-.5f,-.5f,-.5f,.5f,.5f,.5f};
	objectBounds(o,box);
	if (!(o.scale>0 && isfinite(o.scale))) return false;
	for (auto& coord:box) coord*=o.scale;
	if (!car) {
		float foot[3];
		return getCharPos(h,foot[0],foot[1],foot[2]) &&
		       contacts::capsuleBox(foot,prone(h),o.pos,o.basis,box,.36f);
	}
	ObjectPose p;
	if (!carPose(h,p)) return false;
	float half[3]={1,2,.8f};
	const int model = carInfo(h).model;
	if (model>=400 && model<=611 && model!=594) {
		const auto& b = vehicleBounds256[model-400];
		for (int i=0; i<3; ++i) {
			half[i]=(b[i+3]-b[i])/512.f;
			const float center=(b[i+3]+b[i])/512.f;
			for (int j=0; j<3; ++j) p.pos[j]+=center*p.basis[i][j];
		}
	}
	return contacts::boxes(p.pos,p.basis,half,o.pos,o.basis,box);
}

// CTaskSimpleHoldEntity::SetPedPosition. A ped node is not a HAnim tag.
// Flag 0x10 transforms both the offset and the object axes by the bone.
void Host::composeHeld(Object& o,const ObjectPose& actor) {
	ObjectPose bone{},local{};
	if (!heldBone(o.parentHandle,o.holdNode,bone)) {
		bone.pos[0]=(o.holdNode==5 || o.holdNode==34) ? -.3f : .3f;
		bone.pos[1]=.35f;
		bone.pos[2]=.9f;
		bone.rotate(0,0,0);
	}
	if (!(o.holdFlags&0x10)) bone.rotate(0,0,0);
	local.compose(bone,o.local);
	o.compose(actor,local);
}

void Host::dropHeld(int actor, int hand, bool throwing) {
	auto* o = objects.held(actor,hand);
	if (!o) return;
	updateAttachments();
	o->detach();
	o->dynamic = true;
	o->frozen = false;
	if (throwing) {
		const float yaw=getCharHeading(actor)*DEG_TO_RAD;
		o->velocity[0]=-sinf(yaw)*6;
		o->velocity[1]=cosf(yaw)*6;
		o->velocity[2]=2;
	}
}

bool Host::attachObject(int h, Parent kind, int parent, const ObjectPose& local) {
	auto* o = objects.get(h);
	if (!o || !o->health || wouldCycle(Parent::Object, h, kind, parent)) return false;
	ObjectPose pose;
	if (!parentPose(kind, parent, pose)) return false;
	o->parent = kind;
	o->parentHandle = parent;
	o->local = local;
	o->compose(pose, local);
	o->dynamic = false;
	o->hand = 0;
	o->stopTurning();
	for (float& v : o->velocity) v = 0;
	o->dirty = true;
	return true;
}

bool Host::linkCar(int h,Parent kind,int parent,const ObjectPose& local,bool trailer) {
	if (h<1 || h>CarSlots || parent<1 || (kind!=Parent::Object && kind!=Parent::Car && kind!=Parent::Hook) ||
	    (kind==Parent::Car && parent>CarSlots) || wouldCycle(Parent::Car,h,kind,parent)) return false;
	ObjectPose base,child;
	if (!parentPose(kind,parent,base) || !carPose(h,child)) return false;
	if (kind==Parent::Car && vehicleArea(h)!=vehicleArea(parent)) return false;
	for (float n:local.pos) if (!isfinite(n) || fabsf(n)>32767) return false;
	CarLink l{local,kind,parent,0,0,trailer};
	if (trailer) {
		for (int i=1; i<=CarSlots; ++i) if (i!=h && towing(i,parent)) return false;
		const int cab=carInfo(parent).model, model=carInfo(h).model;
		// Derive front and rear coupling points from the cached COL extents.
		l.hitch=cab>=400 && cab<=611 && cab!=594 ? vehicleBounds256[cab-400][1]/256.f : -2.f;
		l.drawbar=model>=400 && model<=611 && model!=594 ? vehicleBounds256[model-400][4]/256.f : 2.f;
		l.drawbar=fmaxf(.5f,l.drawbar+.15f);
		l.local.pos[2]=fabsf(child.pos[2]-base.pos[2])<2.f ? child.pos[2]-base.pos[2] : 0;
	}
	links[h-1]=l;
	linked|=entity_limits::vehicleBit(h-1);
	updateAttachments();
	return true;
}

void Host::unlinkCar(int h,float pitch,float heading,float strength,bool spin) {
	if (h<1 || h>CarSlots || !(linked & (entity_limits::vehicleBit(h-1)))) return;
	linked&=~(entity_limits::vehicleBit(h-1));
	links[h-1]={};
	pitch=remainderf(pitch,360.f)*DEG_TO_RAD;
	heading=remainderf(heading,360.f)*DEG_TO_RAD;
	strength=fmaxf(-250.f,fminf(250.f,strength));
	const float impulse[]={-sinf(heading)*cosf(pitch)*strength,cosf(heading)*cosf(pitch)*strength,
	                       sinf(pitch)*strength};
	releaseLinked(h,impulse,spin);
}

void Host::updateAttachments() {
	// Resolve parents before children without recursion on the ARM9 stack.
	uint32_t pending = 0;
	for (int i = 0; i < ObjectPool::Capacity; ++i) {
		const auto& o = objects.slots[i];
		if (o.used && o.parent != Parent::None) pending |= 1u << i;
	}
	uint32_t actors = mounted;
	auto cars=linked;
	while (pending || actors || cars) {
		const auto before = pending, prevActors = actors;
		const auto prevCars=cars;
		const auto waiting=[&](Parent kind,int h) {
			if (kind == Parent::Hook && h > 1) {
				const auto& r = hoists[h-1];
				if (r.kind == Parent::Object) return bool(pending & (1u<<(r.source-1)));
				kind = r.kind;
				h = r.source;
			}
			return kind==Parent::Car && h>0 && h<=CarSlots && (cars & (entity_limits::vehicleBit(h-1)));
		};
		for (auto bits=cars; bits; bits&=bits-1) {
			const int i=entity_limits::firstVehicle(bits);
			const auto& l=links[i];
			if (waiting(l.kind,l.parent) || (l.kind==Parent::Object && (pending & (1u<<(l.parent-1))))) continue;
			cars&=~entity_limits::vehicleBit(i);
			ObjectPose base,pose;
			if (!parentPose(l.kind,l.parent,base) || !carPose(i+1,pose)) { unlinkCar(i+1); continue; }
			if (l.trailer) {
				// CTrailer. Keep the drawbar on the hitch and limit jackknifing in reverse.
				const float x=base.pos[0]+l.hitch*base.basis[1][0],y=base.pos[1]+l.hitch*base.basis[1][1];
				const float dx=x-pose.pos[0],dy=y-pose.pos[1];
				const float along=dx*base.basis[1][0]+dy*base.basis[1][1];
				const float side=dx*base.basis[0][0]+dy*base.basis[0][1];
				const float yaw=fabsf(side)<.001f && along<=0 ? 0.f :
					fminf(75.f,fmaxf(-75.f,atan2f(-side,along)*RAD_TO_DEG));
				const float lift=carInfo(l.parent).model==525 ? componentOffset(l.parent)*1.2f : 0.f;
				const float pitch=atan2f(lift,l.drawbar*2)*RAD_TO_DEG;
				pose.rotate(pitch,0,base.heading+yaw);
				pose.pos[0]=x-l.drawbar*pose.basis[1][0];
				pose.pos[1]=y-l.drawbar*pose.basis[1][1];
				pose.pos[2]=base.pos[2]+l.hitch*base.basis[1][2]+l.local.pos[2]+lift*.5f;
			} else pose.compose(base,l.local);
			placeLinked(i+1,pose,l.kind==Parent::Car ? l.parent : 0);
		}
		for (uint32_t bits = actors; bits; bits &= bits - 1) {
			const int i = __builtin_ctz(bits);
			auto& m = mounts[i];
			if (waiting(m.kind,m.handle)) continue;
			if (m.kind == Parent::Object && (pending & (1u << (m.handle - 1)))) continue;
			ObjectPose pose;
			if (isCharDead(m.actor) || !parentPose(m.kind, m.handle, pose)) detachChar(m.actor);
			else {
				for (int j = 0; j < 3; ++j)
					pose.pos[j] += m.offset[0]*pose.basis[0][j] + m.offset[1]*pose.basis[1][j] + m.offset[2]*pose.basis[2][j];
				float heading = pose.heading + m.facing + m.turn;
				if (heading >= 360) heading -= 360;
				if (heading < 0) heading += 360;
				placeMounted(m.actor, pose.pos[0], pose.pos[1], pose.pos[2], heading);
			}
			actors &= ~(1u << i);
		}
		for (int i = 0; i < ObjectPool::Capacity; ++i) {
			if (!(pending & (1u << i))) continue;
			auto& o = objects.slots[i];
			if (waiting(o.parent,o.parentHandle)) continue;
			if (o.parent == Parent::Char && actors) {
				auto* m = mountFor(o.parentHandle);
				if (m && (actors & (1u << (m - mounts)))) continue;
			}
			if (o.parent == Parent::Object && (pending & (1u << (o.parentHandle-1)))) continue;
			ObjectPose pose;
			if (parentPose(o.parent, o.parentHandle, pose)) {
				if (o.hand && o.parent==Parent::Char) composeHeld(o,pose);
				else o.compose(pose, o.local);
				o.dirty = true;
			} else o.detach();
			pending &= ~(1u << i);
		}
		if (before == pending && actors == prevActors && cars==prevCars) break;
	}
}

// CCamera::TakeControlAttachToEntity. The local forward vector is computed
// once when binding. Vehicle pitch and bank affect both offset and direction.
bool Vm::resolveCamera(const CameraRig& rig, CameraView& view) {
	if (!m_host) return false;
	if (rig.mount != Parent::None) {
		ObjectPose pose;
		if (!m_host->parentPose(rig.mount, rig.owner, pose)) return false;
		for (int j = 0; j < 3; ++j) {
			auto project = [&](const float v[3]) {
				return pose.basis[0][j]*v[0] + pose.basis[1][j]*v[1] + pose.basis[2][j]*v[2];
			};
			view.eye[j] = pose.pos[j] + project(rig.offset);
			if (rig.aim == Parent::None) view.target[j] = view.eye[j] + project(rig.forward);
			else if (rig.aim == rig.mount && rig.target == rig.owner) view.target[j] = pose.pos[j];
		}
	} else {
		for (int i = 0; i < 3; ++i) view.eye[i] = m_camera.fixed.eye[i];
	}
	if (rig.aim != Parent::None) {
		float* p = view.target;
		if (rig.aim != rig.mount || rig.target != rig.owner) {
			if (rig.aim == Parent::Car) {
				if (!m_host->getCarPos(rig.target, p[0], p[1], p[2])) return false;
			} else if (!m_host->getCharPos(rig.target, p[0], p[1], p[2])) return false;
		}
		if (rig.aim == Parent::Char) p[2] += 1.f;
	}
	view.roll = rig.tilt;
	return true;
}

void Vm::refreshCamera() {
	if (m_camera.rig.active() && !resolveCamera(m_camera.rig, m_camera.mounted)) m_camera = {};
}

void Vm::bindCamera(const CameraRig& rig, int style) {
	CameraView next;
	if (!resolveCamera(rig, next)) return;
	if (style == 1) {
		refreshCamera();
		CameraView previous = m_host->gameCamera();
		m_camera.apply(previous);
		m_camera.beginBlend(previous);
	} else m_camera.remaining = 0;
	m_camera.pendingEye = m_camera.pointing = false;
	m_camera.move = {};
	m_camera.track = {};
	m_camera.rig = rig;
	m_camera.mounted = next;
}

// CAEAudioEngine mission slots 1..4. Slot zero belongs to the active exchange.
void Vm::clearVoice(int slot) {
	auto& v = m_voices[slot];
	if (v.playing && m_host) m_host->stopVoice(slot);
	if (slot>=1 && slot<=4 && m_host) {
		if (v.clip.whole()) {
			for (int i=5;i<VoiceCount;++i) if (m_voices[i].bankSlot==slot) clearVoice(i);
			m_host->releaseMissionBank(slot);
		} else if (v.ready) m_host->releaseMissionSample(slot);
	}
	v = {};
}

void Vm::loadVoice(int slot, VoiceClip clip, bool play) {
	clearVoice(slot);
	if (!m_host || !m_host->scriptAudioAvailable() || !clip.bank) {
		m_voices[slot].unavailable = true;
		return;
	}
	auto& v = m_voices[slot];
	v.clip = clip;
	v.requested = play;
	serviceVoice(slot, 0);
}

void Vm::serviceVoice(int slot, uint32_t ms) {
	auto& v = m_voices[slot];
	if (!v.clip.bank || !m_host) return;
	if (!m_host->scriptAudioAvailable()) {
		clearVoice(slot);
		v.unavailable = true;
		return;
	}
	auto& src = v.source;
	if (src.spatial && src.parent != Parent::None && v.busy()) {
		float x,y,z;
		const bool found = src.parent == Parent::Char ? m_host->getCharPos(src.handle,x,y,z) :
		                   src.parent == Parent::Car ? m_host->getCarPos(src.handle,x,y,z) :
		                   m_host->getObjectPos(src.handle,x,y,z);
		if (found) { src.xyz[0] = x; src.xyz[1] = y; src.xyz[2] = z; }
		else src.parent = Parent::None;
	}
	if (v.playing) {
		v.playing = m_host->voicePlaying(slot);
		v.ended = !v.playing;
		if (v.playing && src.spatial) m_host->positionVoice(slot,src.xyz);
		if (!v.playing && slot > 4) v = {};
		return;
	}
	if (v.ready && !v.requested) return;
	if (!v.ready) {
		if (v.clip.whole()) v.ready=m_host->retainMissionBank(slot,v.clip.bank);
		else if (slot>=1 && slot<=4) v.ready=m_host->retainMissionSample(slot,v.clip.bank,v.clip.sample);
		else v.ready=m_host->sampleReady(v.clip.bank,v.clip.sample);
	}
	if (v.ready && (!v.requested || m_host->playVoice(slot, v.clip.bank, v.clip.sample, src.spatial ? src.xyz : nullptr))) {
		v.playing = v.requested;
		if (v.playing && slot>=5) m_host->configureEvent(slot,v.event);
		v.requested = false;
		v.waitMs = 0;
	} else if (ms >= 2000 - v.waitMs) {
		// A missing sample must not trap a mission in a polling loop.
		clearVoice(slot);
		v.unavailable = true;
	} else v.waitMs += ms;
}

static int speechIndex(int actor) {
#ifndef ARM9
	if (actor>=2 && actor<=26) return actor+15;
#endif
	return actor == 1 ? 0 : actor >= 100 && actor < 116 ? actor-99 : -1;
}

bool Vm::ambientSpeechMuted(int actor) const {
	const int index=speechIndex(actor);
	return m_silence || (index>=0 && m_mutes[index]);
}

int Vm::speechSlot(int actor) const {
	for (int i=5;i<VoiceCount;++i) {
		const auto& v=m_voices[i];
		if (v.speechOp && v.source.handle==actor && v.busy()) return i;
	}
	return -1;
}

void Vm::stopSpeech(int actor) {
	const int slot=speechSlot(actor);
	if (slot>=0) clearVoice(slot);
}

// CAEPedSpeechAudioEntity::AddSayEvent. Never evict conversation or mission
// slots. A mapped variant may still be waiting for the DS bank to stream.
int Vm::say(int actor,int sound,int op,bool overrideSilence,bool ignoreMute,bool frontEnd) {
	const int index=speechIndex(actor);
	if (!m_host || index<0 || !m_host->doesCharExist(actor) || m_host->isCharDead(actor) ||
	    !m_host->scriptAudioAvailable() || (m_silence && !overrideSilence) ||
	    // DisablePedSpeechForScriptSpeech reserves the actor for explicit
	    // AddScriptSayEvent lines, even against forced ambient contexts.
	    (op!=0x09D6 && (m_mutes[index] & 2)) ||
	    (!ignoreMute && (m_mutes[index] & 5)) ||
	    (m_voices[0].busy() && m_chat.speaker()==actor)) return -1;
	const bool priority=op==0x09D5 || op==0x09D6;
	const VoiceClip clip=op==0x09D6 ? (sound>=2000 ? VoiceClip::script(sound) : VoiceClip::event(sound)) :
	                     VoiceClip::speech(index ? m_host->speechModel(actor) : 0,sound,m_timeMs);
	if (!clip.bank) return -1;
	int slot=speechSlot(actor);
	if (slot>=0 && !priority) return -1;
	if (slot<0) for (int i=5;i<VoiceCount;++i) {
		const auto& other=m_voices[i];
		if (!other.busy()) { slot=i; break; }
		if (priority && other.speechOp && other.speechOp!=0x09D5 && other.speechOp!=0x09D6) slot=i;
	}
	if (slot<0) return -1;
	clearVoice(slot);
	auto& v=m_voices[slot];
	v.speechOp=op;
	v.clip=clip;
	v.source.parent=Parent::Char;
	v.source.handle=actor;
	v.source.spatial=!frontEnd;
	v.requested=true;
	serviceVoice(slot,0);
	return clip.sample;
}

void Vm::clearConversation() {
	clearVoice(0);
	m_chat = {};
}

void Vm::resetDialogue() {
	if (m_host) m_host->missionAmbience(0);
	clearConversation();
	for (int i = 1; i < VoiceCount; ++i) clearVoice(i);
	m_silence = false;
	memset(m_mutes, 0, sizeof m_mutes);
}

void Vm::conversationActorRemoved(int actor) {
	stopSpeech(actor);
	if (m_chat.actor == actor) clearConversation();
	const int i = speechIndex(actor);
	if (i >= 0) m_mutes[i] = 0;
}

bool Vm::canConverse(int actor) const {
	if (!m_host || !actor || actor != m_chat.actor || !m_chat.count || m_chat.building ||
	    (m_silence && m_chat.stage == Conversation::Waiting) || m_host->isPlayerDead() || m_host->isCharDead(actor) ||
	    m_host->charInAnyCar(actor) || m_host->isPlayerInAnyCar()) return false;
	float x, y, z, px, py, pz;
	if (!m_host->getCharPos(actor, x, y, z)) return false;
	m_host->getPlayerPos(px, py, pz);
	x -= px; y -= py; z -= pz;
	return x*x + y*y + z*z <= 16.f;
}

void Vm::startLine(Conversation::Stage stage) {
	auto& c = m_chat;
	const auto& node = c.nodes[c.index];
	c.stage = stage;
	c.remaining = stage == Conversation::Reply ? 900 : 3000;
	clearVoice(0);
	const int i = speechIndex(c.speaker());
	if (i < 0 || (m_mutes[i] & (node.scripted ? 5 : 7))) return;
	const int sound = node.sound[stage == Conversation::Reply ? 1+c.choice : 0];
	const auto clip = node.scripted ? VoiceClip::script(sound)
	                                : VoiceClip::speech(i == 0 ? 0 : m_host->speechModel(c.actor), sound);
	if (clip.bank) stopSpeech(c.speaker());
	loadVoice(0, clip, true);
}

void Vm::advanceDialogue(uint32_t ms) {
	for (int i = 0; i < VoiceCount; ++i) if (m_voices[i].clip.bank) serviceVoice(i, ms);
	auto& c = m_chat;
	if (!c.actor || c.building || !c.count || c.stage == Conversation::Done) return;
	if (!m_host || !m_host->doesCharExist(c.actor) || m_host->isCharDead(c.actor)) {
		clearConversation();
		return;
	}
	const bool wasNear = c.nearby;
	c.nearby = c.enabled && canConverse(c.actor);
	if (!c.nearby) {
		if (wasNear) clearVoice(0);
		return;
	}
	if (c.stage == Conversation::Waiting || (!wasNear && c.stage == Conversation::Question)) {
		startLine(c.nodes[c.index].terminal ? Conversation::Ending : Conversation::Question);
		return;
	}
	c.remaining = ms < c.remaining ? c.remaining-ms : 0;
	if (c.stage == Conversation::Question) {
		const int answer = m_host->conversationAnswer();
		if (answer != 1 && answer != 2) return;
		c.choice = answer-1;
		startLine(Conversation::Reply);
		return;
	}
	if (c.remaining || m_voices[0].busy()) return;
	if (c.stage == Conversation::Reply) {
		const char* next = c.key();
		for (int i = 0; i < c.count; ++i) {
			if (!eqNoCase(c.nodes[i].key, next)) continue;
			c.index = i;
			startLine(c.nodes[i].terminal ? Conversation::Ending : Conversation::Question);
			return;
		}
	}
	// Keep the last branch queryable until CLEAR_CONVERSATION_FOR_CHAR.
	c.stage = Conversation::Done;
}

void CarCheck::watch(Host& host, int car, float distance, int time, uint8_t flags, int count) {
	if (!isfinite(distance) || distance < 0 || time < 0 || !host.getCarPos(car, x, y, z)) return;
	distance2 = distance * distance;
	limit = time > 0 ? time : 1;
	elapsed = warpRoofMs = retryMs = 0;
	warp = flags;
	nodes = count < 1 ? 1 : count > 8 ? 8 : count;
}

void CarCheck::tick(Host& host, int car, uint32_t dt) {
	if (host.isCarDead(car)) { *this = {}; return; }
	const bool flipped = (roofEnabled || (warp & Flipped)) && host.isCarUpsideDown(car);
	// 0190/0191 must not restart a separate 072F recovery countdown.
	auto advance = [dt](uint16_t ms) { return dt >= 2001u - ms ? 2001u : ms + dt; };
	roofMs = flipped && roofEnabled ? advance(roofMs) : 0;
	warpRoofMs = flipped && (warp & Flipped) ? advance(warpRoofMs) : 0;
	if (!limit) return;
	float px, py, pz;
	if (!host.getCarPos(car, px, py, pz)) { *this = {}; return; }
	const float dx = px - x, dy = py - y, dz = pz - z;
	const uint32_t before=elapsed;
	// Measure cumulative displacement from the anchor, not per-frame movement.
	if (dx*dx + dy*dy + dz*dz > distance2) {
		x = px; y = py; z = pz;
		elapsed = 0;
	} else elapsed += dt > limit - elapsed ? limit - elapsed : dt;
	if (!warp) return;
	// Give the driver one chance to back out before the scripted warp.
	if ((warp & Stuck) && limit>=2000 && before<limit/2 && elapsed>=limit/2 &&
	    elapsed<limit && !flipped && !host.carInWater(car)) host.tryUnstick(car);
	retryMs = dt >= retryMs ? 0 : retryMs - dt;
	if (retryMs) return;
	const bool recover = ((warp & Stuck) && stuck()) || warpRoofMs > 2000 ||
	                     ((warp & Water) && host.carInWater(car));
	if (!recover) return;
	retryMs = 1000;
	if (host.recoverCar(car, nodes)) {
		host.getCarPos(car, x, y, z);
		elapsed = roofMs = warpRoofMs = 0;
	}
}

bool Vm::locateParticle(int index) {
	auto& b=effects.bindings[index];
	auto& s=effects.slots[index+WorldEffects::Count];
	ObjectPose p{};
	if (!m_host || !m_host->parentPose(b.parent,b.owner,p)) return false;
	s.area = b.parent==Parent::Char ? m_host->charArea(b.owner) :
	         b.parent==Parent::Car ? m_host->vehicleArea(b.owner) : m_host->objects.get(b.owner)->area;
	float offset[3]={b.offset[0],b.offset[1],b.offset[2]};
	// Approximate bone anchors in the actor frame without requiring a drawn skeleton.
	switch (b.bone) {
	case 8: case 5: offset[2]+=.78f; break;
	case 24: case 34: offset[0]+=b.bone==24 ? .32f : -.32f; offset[1]+=.25f; break;
	case 43: case 53: offset[0]+=b.bone==53 ? .15f : -.15f; offset[2]-=.85f; break;
	}
	for (int j=0; j<3; ++j) {
		auto project=[&](const float* v) {
			return v[0]*p.basis[0][j]+v[1]*p.basis[1][j]+v[2]*p.basis[2][j];
		};
		p.pos[j]+=project(offset);
		b.drift[j]=project(b.direction);
		if (!isfinite(p.pos[j]) || !isfinite(b.drift[j])) return false;
	}
	s.x=p.pos[0]; s.y=p.pos[1]; s.z=p.pos[2];
	return true;
}

bool Vm::locateFire(WorldEffects::Slot& s) {
	const int h=s.owner<0 ? -s.owner : s.owner;
	if (s.owner<0) {
		if (m_host->isCarDead(h) || !m_host->carFirePoint(h,s.x,s.y,s.z)) return false;
		s.area=m_host->vehicleArea(h);
	} else {
		if (m_host->isCharDead(h) || !m_host->getCharPos(h,s.x,s.y,s.z)) return false;
		s.area=m_host->charArea(h);
	}
	return true;
}

void Vm::updateFires(uint32_t ms) {
	for (int i=0; i<WorldEffects::Count; ++i) {
		auto& s=effects.slots[i];
		if (!s.playing || !s.owner) continue;
		if (!locateFire(s)) { effects.detach(s.owner); continue; }
		if (m_host->stepFire(s,s.remaining && ms>s.remaining ? s.remaining : ms)) continue;
		const unsigned interval=s.owner<0 ? 5000 : 500;
		if (ms<interval-s.burnMs) { s.burnMs+=ms; continue; }
		const unsigned elapsed=ms-(interval-s.burnMs);
		s.burnMs=elapsed%interval;
		if (s.owner<0) {
			const int car=-s.owner;
			effects.detach(s.owner);
			m_host->fireDamage(-car);
		} else if (s.owner!=1) {
			const int owner=s.owner;
			for (unsigned n=1+elapsed/interval; n && s.playing && s.owner==owner; --n) {
				m_host->fireDamage(owner);
				if (m_host->isCharDead(owner)) { effects.detach(owner); break; }
			}
		}
	}
}

// CMessages: keep queued keys, but snapshot displayed briefs before GXT unload.
void Vm::showMessage(bool big,const HudMessage& msg) {
	(big ? m_hud.big : m_hud.small)=msg;
	if (!m_host) return;
	if (big) {
		m_host->clearScriptBanner();
		if (eqNoCase(msg.key,"M_PASS") || eqNoCase(msg.key,"M_PASSD") || eqNoCase(msg.key,"M_PASSR"))
			m_host->printBigNumber(msg.key,msg.numbers[0],msg.remaining,msg.style);
	} else if (msg.remember && msg.active()) {
		const char* text=m_host->messageText(msg.key);
		const char* insert=*msg.replacement ? m_host->messageText(msg.replacement) : nullptr;
		auto& line=m_briefs[m_nextBrief];
		msg.format(text ? text : msg.key,insert ? insert : *msg.replacement ? msg.replacement : nullptr,line,sizeof line);
		// Menu fonts do not interpret HUD colour tags.
		char* dst=line;
		for (const char* p=line; *p;) {
			if (*p=='~' && p[1] && p[2]=='~') {
				if (p[1]=='n' || p[1]=='N') *dst++=' ';
				p+=3;
			} else {
				*dst++=*p=='\n' ? ' ' : *p;
				++p;
			}
		}
		*dst=0;
		m_nextBrief=(m_nextBrief+1)%3;
		if (m_briefCount<3) ++m_briefCount;
	}
}

void Vm::advanceMessage(bool big,uint32_t ms) {
	auto& current=big ? m_hud.big : m_hud.small;
	auto& queue=big ? m_hud.titles : m_hud.subtitles;
	for (;;) {
		const uint32_t before=current.remaining;
		current.tick(ms);
		if (current.active() || !queue.count) return;
		ms=ms>before ? ms-before : 0;
		showMessage(big,queue.pending[0]);
		queue.remove(0);
	}
}

void Vm::clearMessage(bool big,const char* key,const int* style) {
	auto matches=[&](const HudMessage& msg) {
		return (!key || eqNoCase(key,msg.key)) && (!style || msg.style==*style);
	};
	auto& queue=big ? m_hud.titles : m_hud.subtitles;
	for (int i=queue.count-1;i>=0;--i) if (matches(queue.pending[i])) queue.remove(i);
	auto& current=big ? m_hud.big : m_hud.small;
	if (!matches(current)) return;
	current={};
	if (big && m_host) m_host->clearScriptBanner();
	advanceMessage(big,0);
}

// CGameLogic::UpdateSkip. Ordinary control input must never accept a trip.
void Vm::clearTrip() {
	if (tripBusy() || m_trip.phase==TripSkip::Waiting) m_fade.begin(500,0);
	m_trip={};
}

void Vm::advanceTrip(uint32_t ms) {
	auto& s=m_trip;
	if (!m_host) return;
	if (s.phase==TripSkip::Revealing && !m_fade.active()) s={};
	if (s.phase==TripSkip::Darkening) {
		if (m_host->isPlayerDead() || !m_host->tripEligible(s)) { clearTrip(); return; }
		if (!m_fade.active()) {
			s.phase=TripSkip::Loading;
			s.timer=0;
		}
		return;
	}
	if (s.phase!=TripSkip::Offered) return;
	float x,y,z;
	m_host->getPlayerPos(x,y,z);
	const float dx=s.x-x,dy=s.y-y;
	if (ms>=35000-s.timer || (!s.afterMission && dx*dx+dy*dy<625.f)) { s={}; return; }
	s.timer+=ms;
	s.eligible=!m_fade.active() && !m_fade.alpha && !m_host->isPlayerDead() && m_host->tripEligible(s);
	if (!s.eligible || !m_host->tripPressed()) return;
	s.phase=TripSkip::Darkening;
	m_fade.r=m_fade.g=m_fade.b=0;
	m_fade.begin(2500,31);
	m_host->loadSceneInDirection(s.x,s.y,s.z,s.heading);
}

// While black, only the destination preload advances. Never move a vehicle
// into an unloaded sector. A failed load first restores the original window.
void Vm::serviceTripLoad() {
	auto& s=m_trip;
	if (!tripLoading() || !m_host) return;
	const bool restore=s.phase==TripSkip::Restoring;
	if (!m_host->prepareTrip(s)) {
		if (++s.timer<180) return;
		if (restore) { clearTrip(); return; }
		s.phase=TripSkip::Restoring;
		s.timer=0;
		m_host->getPlayerPos(s.x,s.y,s.z);
		return;
	}
	if (restore || !m_host->tripEligible(s)) { clearTrip(); return; }
	m_host->finishTrip(s);
	s.phase=s.scripted ? TripSkip::Waiting : TripSkip::Revealing;
	if (!s.scripted) m_fade.begin(1500,0);
}

void Vm::update(uint32_t dtMs, uint32_t maxOpsPerThread) {
	if (!m_ready) return;
	if (tripLoading()) { serviceTripLoad(); return; }
	m_menuReturned=m_menuReturnPending;
	m_menuReturnPending=false;
	m_text.count = m_text.windowCount = 0;
	if (auto* sprites = m_host ? m_host->sprites() : nullptr) sprites->begin();
	if (m_host) {
		for (int i = 0; i < MAX_SCRIPT_CARS; ++i) {
			auto& c = m_checks[i];
			if (c.limit || c.roofEnabled) c.tick(*m_host, i + 1, dtMs);
		}
	}
	if (m_host && m_host->mounted) m_host->tickMountedHeading(dtMs);
	m_timeMs += dtMs;
	if (m_rules.moodMs>0) {
		if (dtMs>=uint32_t(m_rules.moodMs)) m_rules.playerMood=m_rules.moodMs=0;
		else m_rules.moodMs-=dtMs;
	}
	advanceGangWar();
	if (m_host) m_host->tickHoists(dtMs);
	if (m_host && (m_host->mounted || m_host->linked)) m_host->updateAttachments();
	m_rules.presentation.tick(dtMs);
	m_camera.tick(dtMs);
	advanceDialogue(dtMs);
	if (m_visibility.areaMs) m_visibility.areaMs=dtMs>=m_visibility.areaMs ? 0 : m_visibility.areaMs-dtMs;
	if (m_visibility.flashMs) m_visibility.flashMs=dtMs>=m_visibility.flashMs ? 0 : m_visibility.flashMs-dtMs;
	advanceMessage(false,dtMs);
	advanceMessage(true,dtMs);
	if (m_hud.tick(dtMs) && m_host) m_host->timerBeep();
	m_objectStep = (dtMs > 100 ? 100 : dtMs) * 0.05f; // CTimer's 50 Hz time step
	for (auto& g : m_looks) if (g.op) updateLook(g, dtMs);
	if (m_host) for (auto& l:searchlights.slots) if (l.handle) l.tick(*m_host,dtMs);
	// Apply only the live portion of the last tick before expiring released fires.
	if (m_host && dtMs) m_host->playerFireExposure(effects);
	if (m_host) updateFires(dtMs);
	effects.tick(dtMs,m_host && m_host->advanceGroundFires(effects,dtMs));
	updateDescents(dtMs);
	if (frenzy.active()) {
		if ((m_host && (m_host->isPlayerDead() || m_host->arrested(1))) ||
		    (frenzy.ms>=0 && dtMs>=unsigned(frenzy.ms))) finishFrenzy(Frenzy::Failed);
		else if (frenzy.ms>=0) frenzy.ms-=dtMs;
	}
	m_rules.siteWait=m_rules.siteWait>dtMs ? m_rules.siteWait-dtMs : 0;
	updatePanels();
	if (m_host) { advanceObjects(dtMs); advancePendingAnim(dtMs); advanceSocial(dtMs); }
	advanceRoutes();
	advanceSequences();
	if (m_host) { advanceSpots(); advanceEvents(); streetVisits(); }
	if (m_fade.active()) {
		auto& f = m_fade;
		f.elapsed += dtMs < f.duration - f.elapsed ? dtMs : f.duration - f.elapsed;
		f.alpha = (uint8_t)(f.start + ((int)f.target - f.start) * (int64_t)f.elapsed / f.duration);
	}
	advanceTrip(dtMs);
	m_stats.ticks++;
	serviceModels();
	uint8_t activeCount = 0;
	for (int i = 0; i < MAX_THREADS; i++) {
		Thread& t = m_threads[i];
		if (!t.active) continue;
		// Local timers 32@ (timerA) and 33@ (timerB) advance every tick (CTheScripts::Process)
		t.locals[32].i += (int32_t)dtMs;
		t.locals[33].i += (int32_t)dtMs;
		if (t.skipArmed && m_host && m_host->skipPressed()) {
			// Stock targets point at 0701. Interrupt WAIT and unwind only
			// subroutine calls made inside this thread's skippable block.
			t.skipArmed = false;
			if (t.sceneTicket) m_host->cancelScene(t.sceneTicket);
			t.sceneTicket = 0;
			t.wakeTimeMs = m_timeMs;
			t.stackDepth = t.skipDepth;
			t.andOrState = 0;
			updatePc(t,t.skipLabel);
			if (t.skipLabel < 0) t.inMain = t.skipInMain;
		}
		// CRunningScript::DoDeathArrestCheck / ResetIP. Resume the
		// mission wrapper after its outermost GOSUB, even inside WAIT.
		if (t.usesCleanup && t.deathArrestCheck && !t.doneDeathArrest &&
		    t.stackDepth && m_host && m_hasMissionFlag && globalInt(m_missionFlagOff) &&
		    (m_host->isPlayerDead() || m_host->arrested(1))) {
			if (t.sceneTicket) m_host->cancelScene(t.sceneTicket);
			t.sceneTicket=0;
			t.skipArmed=false;
			t.ip=t.stack[0];
			t.inMain=(t.mainReturns & 1)!=0;
			t.stackDepth=t.andOrState=0;
			t.doneDeathArrest=true;
			t.wakeTimeMs=m_timeMs;
			setGlobalInt(m_missionFlagOff,0);
		}
		if (!t.faulted && (int32_t)(m_timeMs - t.wakeTimeMs) >= 0 &&
		    !(t.sceneTicket && m_host && m_host->loadingScene() == t.sceneTicket)) {
			t.sceneTicket = 0;
			uint32_t ops = 0;
			bool traced=false;
#ifndef ARM9
			m_inEvent = t.streamSlot==EventSlot;
			m_inMissionThread = t.isMission;
#endif
			while (t.active && !t.faulted && ops < maxOpsPerThread) {
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_RYDERTEST)
				const uint32_t before = t.ip - t.baseIp;
#endif
				const int r = stepThread(t,traced);
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_RYDERTEST)
				if (t.baseIp == missionOffset(12) && before < 13667 && t.ip - t.baseIp == 13667) {
					if (FILE* out = fopen("fat:/sanopendreas_ryder.txt", "a")) {
						fprintf(out, "branch +%lu -> +%lu condition=%d\n",
						        (unsigned long)before, (unsigned long)(t.ip - t.baseIp), t.condResult);
						fclose(out);
					}
				}
#endif
				ops++;
				if (r != 0) break;
			}
#ifndef ARM9
			m_inEvent = m_inMissionThread = false;
#endif
		}
		if (t.mapScript==Thread::Barber && (!t.active || t.faulted || (int32_t)(m_timeMs-m_barberDeadline)>=0)) {
			t.active=false;
			m_barber.thread=-1;
			unloadStreamedScript(Thread::Barber);
		}
		if (t.faulted) { releaseModels(t); if (t.streamSlot>=0) t.active=false; }
		if (t.active) activeCount++;
		else if (events.brainThread != i && events.pairThread != i) releaseLocals(t);
	}
	if (m_host) m_host->updateAttachments();
	for (int i=0; i<WorldEffects::Count; ++i) {
		auto& s=effects.slots[i+WorldEffects::Count];
		if (s.kind!=WorldEffects::Free && effects.bindings[i].parent!=Parent::None && !locateParticle(i))
			s={};
	}
	if ((events.brainThread>=0 && !m_threads[events.brainThread].active) ||
	    (events.pairThread>=0 && !m_threads[events.pairThread].active)) finishBrain();
	if (auto* radar = m_host ? m_host->scriptRadar() : nullptr) {
		if (searchlights.serial) for (auto& marker:radar->slots) if (marker.target==ScriptRadar::Searchlight) {
			auto* l=searchlights.get(marker.handle);
			if (!l) { marker.target=ScriptRadar::Free; ++radar->version; continue; }
			if ((int)marker.x!=(int)l->origin.x || (int)marker.y!=(int)l->origin.y || marker.area!=l->area)
				++radar->version;
			marker.x=l->origin.x; marker.y=l->origin.y; marker.z=l->origin.z; marker.area=l->area;
		}
		const bool active = m_missionRunning || (m_hasMissionFlag && globalInt(m_missionFlagOff));
		if (active != radar->onMission) { radar->onMission = active; ++radar->version; }
	}
	m_stats.activeThreads = activeCount;
}

int Vm::stepThread(Thread& t,bool& traced) {
	const uint32_t opIp = t.ip;
	const uint16_t raw = readU16(t);
	if (t.faulted) { t.active = false; return 2; }
	const uint16_t op = raw & 0x7FFFu;
	t.notFlag = (raw & 0x8000u) != 0;
#ifdef SCM_TEST_COVERAGE
	if (op<0xA4F) observed[op]=true;
#endif
	m_stats.commandsExecuted++;
	if (t.debugEnabled && !traced && m_host) {
		m_host->debugStep(t.name,opIp,raw);
		traced=true;
	}

	// A script can move a parent and query or detach a child within the
	// same tick, before the normal end-of-tick attachment update.
	auto currentObject = [&](int h) {
		auto* o = m_host ? m_host->objects.get(h) : nullptr;
		if (o && o->parent != Parent::None) m_host->updateAttachments();
		return o;
	};
	auto position = [&](Parent kind, int handle, float* pos) {
		if (!m_host) return false;
		if (kind == Parent::Char) return m_host->getCharPos(handle, pos[0], pos[1], pos[2]);
		if (kind == Parent::Car) return m_host->getCarPos(handle, pos[0], pos[1], pos[2]);
		const auto* o = currentObject(handle);
		if (!o) return false;
		memcpy(pos, o->pos, sizeof o->pos);
		return true;
	};
	// LOCATE uses independent radii. IN_AREA uses two unordered corners.
	// drawSphere is a display flag and never changes the containment test.
	auto spatial = [&](Parent subject, Parent target, int dims, int mode, bool area, bool stopped) {
		const bool relative = target != Parent::None;
		const int radius = relative ? 2 : 1 + dims;
		collectParams(t, radius + dims + 1);
		const int id = m_params[0].i;
		float point[3], center[3]{};
		if (t.faulted || !position(subject, id, point) ||
		    (relative && !position(target, m_params[1].i, center))) {
			updateCompareFlag(t, false);
			return 0;
		}
		// Stock cart markers compare against the actor centre, while the DS
		// host supplies CJ's feet. Keep the marker at the original position.
		if (t.mapScript==Thread::FoodVendor && subject==Parent::Char && id==1 && dims==3) point[2]+=.9f;
		const bool draw = m_params[radius + dims].i != 0;
		float size = 0.f;
		bool inside = true;
		for (int i = 0; i < dims; ++i) {
			const float b = m_params[radius + i].f;
			if (!relative) center[i] = m_params[1 + i].f;
			if (area) {
				const float a = center[i];
				inside &= (point[i] >= a && point[i] <= b) || (point[i] >= b && point[i] <= a);
				if (draw) center[i] = (a + b) * .5f;
				if (draw && i == 0) size = fabsf(b-a) * .5f;
			} else {
				inside &= fabsf(point[i] - center[i]) <= b;
				if (i == 0) size = b;
			}
		}
		if (draw && size > 0.f) {
			if (!relative && dims == 2) center[2] = point[2];
			m_host->drawLocation(center[0], center[1], center[2], size);
		}
		if (inside && mode) inside = m_host->charInAnyCar(id) == (mode == 2);
		if (inside && stopped) inside = subject == Parent::Car ? m_host->carStopped(id) : m_host->charStopped(id);
		updateCompareFlag(t, inside);
		return 0;
	};
	auto storeGlobalOrLocalInt = [&](int32_t v) {
		m_params[0].i = v;
		storeParams(t, 1);
	};
	auto storeGlobalOrLocalFloat = [&](float v) {
		m_params[0].f = v;
		storeParams(t, 1);
	};

	if (t.mapScript==Thread::Barber) {
		// Keep the HUD, clothes snapshot and mission voice slots with Ryder.
		switch (op) {
		case 0x03CF: collectParams(t,2); return 0;
		case 0x03D0: case 0x03D2:
			collectParams(t,1);
			if (!t.faulted) updateCompareFlag(t,true);
			return 0;
		case 0x03D1: case 0x040D: collectParams(t,1); return 0;
		case 0x03F0: case 0x08F8: collectParams(t,1); return 0;
		case 0x0793: return 0;
		case 0x075F:
			storeGlobalOrLocalInt(barberShop()->count);
			return 0;
		case 0x009A: {
			collectParams(t,5);
			if (!m_host->prepareVendor(m_params[1].i)) {
				t.ip=opIp;
				t.wakeTimeMs=m_timeMs+100;
				return 1;
			}
			m_barber.actor=m_host->createVendor(m_params[0].i,m_params[1].i,
			    m_params[2].f,m_params[3].f,m_params[4].f);
			if (!m_barber.actor) { t.active=false; return 2; }
			storeGlobalOrLocalInt(m_barber.actor);
			for (int i=0;i<3;++i) m_barber.chair[i]=mapGlobal(t,2712+i*4)->f;
			return 0;
		}
		case 0x0173:
			collectParams(t,2);
			m_host->turnChar(m_params[0].i,m_params[1].f);
			t.active=false;
			return 2;
		}
	}

	switch (op) {
	// --- Control flow & threads ---------------------------------------------
	case 0x0000: // NOP
		return 0;
	case 0x01BD: // GET_GAME_TIMER
		storeGlobalOrLocalInt((int32_t)(m_timeMs+m_gameTimerOffset));
		return 0;
	case 0x0001: // WAIT ms
		collectParams(t, 1);
		t.wakeTimeMs = m_timeMs + (uint32_t)(m_params[0].i > 0 ? m_params[0].i : 0);
		return 1;
	case 0x0002: // GOTO addr
		collectParams(t, 1);
		updatePc(t, m_params[0].i);
		return 0;
	case 0x0003: collectParams(t, 1); // SHAKE_CAM
		if (!t.faulted) m_rules.presentation.shakeCam(m_params[0].i);
		return t.faulted ? 2 : 0;
	case 0x004D: // GOTO_IF_FALSE addr
		collectParams(t, 1);
		if (!t.condResult) updatePc(t, m_params[0].i);
		return 0;
	case 0x004E: // TERMINATE_THIS_SCRIPT
		if (t.isMission) m_missionRunning = false;
		t.active = false;
		return 2;
	case 0x004F: { // START_NEW_SCRIPT addr [args...] 0x00
		collectParams(t, 1);
		const uint32_t target = m_params[0].i >= 0 ? (uint32_t)m_params[0].i : t.baseIp + (uint32_t)(-m_params[0].i);
		const int idx = startThread(target, 0, "script", false);
		if (idx >= 0) {
			readNewThreadParams(t, m_threads[idx]);
		} else {
			// Consume args so caller IP stays valid
			Thread dummy{};
			readNewThreadParams(t, dummy);
		}
		return 0;
	}
	case 0x0050: // GOSUB addr
		collectParams(t, 1);
		if (t.stackDepth < MAX_STACK_DEPTH) {
			static_assert(MAX_STACK_DEPTH <= 8);
			const uint8_t bit = 1u << t.stackDepth;
			if (t.inMain) t.mainReturns |= bit;
			else t.mainReturns &= ~bit;
			t.stack[t.stackDepth++] = t.ip;
			updatePc(t, m_params[0].i);
		} else {
			t.faulted = true;
			return 2;
		}
		return 0;
	case 0x0051: // RETURN
		if (t.stackDepth > 0) {
			t.ip = t.stack[--t.stackDepth];
			t.inMain = (t.mainReturns & (1u << t.stackDepth)) != 0;
		}
		else { t.faulted = true; return 2; }
		return 0;
	case 0x0A4E: // DO_DEBUG_STUFF
		++m_stats.debugCounter;
		return 0;
	case 0x00C3: // DEBUG_ON
	case 0x00C4: // DEBUG_OFF
		t.debugEnabled=op==0x00C3;
		return 0;
	case 0x0445: // ARE_ANY_CAR_CHEATS_ACTIVATED
		updateCompareFlag(t,m_vehicleCheat);
		return 0;
	case 0x057E: // SET_PLAYER_IS_IN_STADIUM
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.stadium=m_params[0].i!=0;
		return 0;
	case 0x015B: // SHAKE_PAD
		collectParams(t,3);
		if (t.faulted) return 2;
		if (m_host && !m_params[0].i) {
			const int ms=m_params[1].i,n=m_params[2].i;
			m_host->shakePad(ms<0 ? 0 : ms>65535 ? 65535 : ms,n<0 ? 0 : n>255 ? 255 : n);
		}
		return 0;
	case 0x0A4A: { // GET_PC_MOUSE_MOVEMENT
		float x=0,y=0;
		if (m_host) m_host->mouseDelta(x,y);
		m_params[0].f=x; m_params[1].f=y;
		storeParams(t,2);
		return 0;
	}
	case 0x0A4C: // IS_MOUSE_USING_VERTICAL_INVERSION
		updateCompareFlag(t,m_host && m_host->mouseInverted());
		return 0;
	case 0x09A9: { // GET_HASH_KEY
		char text[256];
		readTextLabel(t,text,sizeof text);
		if (t.faulted) return 2;
		m_params[0].u=gxtKey(text);
		storeParams(t,1);
		return 0;
	}
	case 0x00C5: // RETURN_TRUE
		updateCompareFlag(t, true);
		return 0;
	case 0x00C6: // RETURN_FALSE
		updateCompareFlag(t, false);
		return 0;
	case 0x00D6: { // ANDOR op
		collectParams(t, 1);
		const int32_t v = m_params[0].i;
		if (v == 0) {
			t.andOrState = 0;
			t.condResult = false;
		} else if (v >= 1 && v <= 7) {
			t.andOrState = (uint8_t)(v + 1);
			t.condResult = true;
		} else if (v >= 21 && v <= 27) {
			t.andOrState = (uint8_t)(v + 1);
			t.condResult = false;
		} else {
			t.andOrState = 0;
			t.condResult = false;
		}
		return 0;
	}
	case 0x00D7: { // LAUNCH_MISSION label (starts background thread with no varargs)
		collectParams(t, 1);
		const uint32_t target = m_params[0].i >= 0 ? (uint32_t)m_params[0].i : t.baseIp + (uint32_t)(-m_params[0].i);
		startThread(target, 0, "thread", false);
		return 0;
	}
	case 0x045C: { // FAIL_CURRENT_MISSION, CRunningScript::ResetIP
		Thread* mission = t.isMission ? &t : nullptr;
		if (!mission) {
			for (auto& candidate : m_threads) {
				if (candidate.active && candidate.isMission && !candidate.faulted) {
					mission = &candidate;
					break;
				}
			}
		}
		if (!mission) return 0;
		if (mission->stackDepth) {
			// Return past the outermost GOSUB into the mission's own cleanup script.
			mission->ip = mission->stack[0];
			mission->inMain = (mission->mainReturns & 1) != 0;
			mission->stackDepth = mission->andOrState = 0;
			mission->skipArmed = false;
			mission->wakeTimeMs = m_timeMs;
			return 0;
		}
		// A flat script has no cleanup return address. Run the normal VM cleanup.
		mission->active = false;
	}
	[[fallthrough]];
	case 0x00D8: // MISSION_HAS_FINISHED
		if (!m_trip.afterMission) clearTrip();
		effects.reset();
		searchlights.reset();
		if (events.brainThread >= 0 && &t != &m_threads[events.brainThread]) finishBrain();
		m_restarts.overrideMission = false;
		for (auto& c : m_checks) c = {};
		damage = {};
		// The campaign can set a wanted cap across several missions.
		{
			const auto cap = m_rules.maxWanted;
			memset(m_requestedMods,0,sizeof m_requestedMods);
			finishFrenzy(Frenzy::Failed);
			for (auto& d:descents) {
				if (d.actor && m_host) m_host->freezeChar(d.actor,false);
				d={};
			}
			resetMissionRules();
			m_rules.maxWanted = cap;
		}
		m_minigame = nullptr;
		m_allowOtherHelp = m_clockStored = false;
		resetDialogue();
		m_hud.finishMission();
		clearShopping();
		m_camera = {};
		m_groups = {};
		restoreStoryRelationships();
		resetSequences();
		for (auto& r : m_responses) r = {};
		for (auto& d : m_decisions) d = {};
		if (m_hasMissionFlag) setGlobalInt(m_missionFlagOff, 0);
		m_missionRunning = false;
		if (m_host) {
			for (int h = 1; h <= ObjectPool::Capacity; ++h) {
				const auto* o = m_host->objects.get(h);
				if (o && o->mission) m_host->deleteObject(h);
			}
			if (auto* radar = m_host->scriptRadar()) radar->reset(true);
			for (auto& thread : m_threads) if (thread.isMission) releaseModels(thread);
			m_host->onMissionCleanup();
		}
		return 0;
	case 0x016C: // ADD_HOSPITAL_RESTART
	case 0x016D: // ADD_POLICE_RESTART
	case 0x016E: // OVERRIDE_NEXT_RESTART
	case 0x08DF: // SET_EXTRA_HOSPITAL_RESTART_POINT
	case 0x08E0: // SET_EXTRA_POLICE_STATION_RESTART_POINT
	case 0x09FF: { // SET_RESPAWN_POINT_FOR_DURATION_OF_MISSION
		const bool extra = op == 0x08DF || op == 0x08E0;
		collectParams(t, op == 0x09FF ? 3 : op == 0x016E ? 4 : 5);
		if (t.faulted) return 2;
		const float angle = op == 0x09FF ? 0.f : m_params[extra ? 4 : 3].f;
		RestartPoint point{m_params[0].f, m_params[1].f, m_params[2].f, angle * DEG_TO_RAD};
		if (!isfinite(point.x) || !isfinite(point.y) || !isfinite(point.z) || !isfinite(angle)) return 0;
		if (op == 0x016E) {
			m_restarts.next = point;
			m_restarts.overrideNext = true;
		} else if (op == 0x09FF) {
			m_restarts.mission = point;
			m_restarts.overrideMission = true;
		} else {
			auto& stations = op == 0x016D || op == 0x08E0 ? m_restarts.police : m_restarts.hospital;
			if (extra) {
				if (!isfinite(m_params[3].f)) return 0;
				stations.extra = point;
				stations.radius = m_params[3].f;
			} else stations.add(point, m_params[4].i);
		}
		return 0;
	}
	case 0x01F6: // CANCEL_OVERRIDE_RESTART
		m_restarts.overrideNext = false;
		return 0;
	case 0x0414: // SET_FREE_HEALTH_CARE
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].i==0 || m_params[0].i==1) m_restarts.freeHealthCare = m_params[1].i != 0;
		return 0;
	case 0x08DD: // SWITCH_DEATH_PENALTIES
	case 0x08DE: // SWITCH_ARREST_PENALTIES
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (op == 0x08DD) m_restarts.deathPenalties = m_params[0].i != 0;
		else m_restarts.arrestPenalties = m_params[0].i != 0;
		return 0;
	case 0x0970: // FORCE_DEATH_RESTART
		if (m_host) m_host->setPlayerHealth(0);
		return 0;
	case 0x0974: // RESET_STUFF_UPON_RESURRECTION
		if (m_host) m_host->resetUponResurrection();
		return 0;
	case 0x0111: // SET_DEATHARREST_STATE bool
		collectParams(t, 1);
		t.deathArrestCheck = m_params[0].i != 0;
		return 0;
	case 0x0112: // HAS_DEATHARREST_BEEN_EXECUTED
		updateCompareFlag(t, t.doneDeathArrest);
		return 0;
	case 0x0180: { // DECLARE_MISSION_FLAG $var
		const uint8_t type = readU8(t);
		if (type == PARAM_GLOBAL_VAR) {
			m_missionFlagOff = readU16(t);
			m_hasMissionFlag = true;
		} else if (type == PARAM_GLOBAL_ARR) {
			uint16_t base = 0; int32_t idx = 0;
			readArrayInfo(t, true, base, idx);
			m_missionFlagOff = base + (uint32_t)idx * 4u;
			m_hasMissionFlag = true;
		}
		return 0;
	}
	case 0x03A4: { // SCRIPT_NAME "name"
		char nm[16];
		readTextLabel(t, nm, sizeof nm);
		copyLowerName(t.name, nm);
		return 0;
	}
	case 0x0417: // LOAD_AND_LAUNCH_MISSION_INTERNAL id
		collectParams(t, 1);
		if (m_params[0].i >= 0 && m_params[0].i < MAX_MISSIONS)
			startMission((uint16_t)m_params[0].i);
		return 0;
	case 0x0459: { // TERMINATE_ALL_SCRIPTS_WITH_THIS_NAME "name"
		char nm[16];
		readTextLabel(t, nm, sizeof nm);
		terminateByName(nm);
		return 0;
	}
	case 0x0871: // SWITCH_START
	case 0x0872: { // SWITCH_CONTINUED
		if (op == 0x0871) {
			collectParams(t, 4);
			t.switchVal = m_params[0].i;
			t.switchRemaining = m_params[1].i;
			t.switchDefault = m_params[3].i;
		}
		// Both forms occupy 18 parameters, even for a single case.
		// Ignore padding values (usually -1) but consume their addresses.
		const int pairs = op == 0x0871 ? 7 : 9;
		bool matched = false;
		int32_t target = 0;
		for (int i = 0; i < pairs; ++i) {
			collectParams(t, 2);
			if (t.faulted) return 2;
			if (t.switchRemaining <= 0) continue;
			--t.switchRemaining;
			if (!matched && m_params[0].i == t.switchVal) {
				matched = true;
				target = m_params[1].i;
			}
		}
		if (matched) updatePc(t, target);
		// Without a default case the compiler supplies the end label here.
		else if (!t.switchRemaining) updatePc(t, t.switchDefault);
		return 0;
	}

	// --- Assignment & Casting -----------------------------------------------
	case 0x0004: case 0x0006: // SET_VAR_INT / SET_LVAR_INT
	case 0x04AE: case 0x04AF: // SET_VAR_INT_TO_CONSTANT / SET_LVAR_INT_TO_CONSTANT
	case 0x0084: case 0x0085: case 0x008A: case 0x008B: { // SET_*_INT_TO_*_INT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->i = m_params[0].i;
		return 0;
	}
	case 0x0005: case 0x0007: // SET_VAR_FLOAT / SET_LVAR_FLOAT
	case 0x0086: case 0x0087: case 0x0088: case 0x0089: { // SET_*_FLOAT_TO_*_FLOAT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f = m_params[0].f;
		return 0;
	}
	case 0x008C: case 0x008E: case 0x0090: case 0x0092: { // CSET_*_INT_TO_*_FLOAT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->i = (int32_t)m_params[0].f;
		return 0;
	}
	case 0x008D: case 0x008F: case 0x0091: case 0x0093: { // CSET_*_FLOAT_TO_*_INT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f = (float)m_params[0].i;
		return 0;
	}

	// --- Integer Arithmetic -------------------------------------------------
	case 0x0008: case 0x000A: // ADD_VAL_TO_INT_VAR / LVAR
	case 0x0058: case 0x005A: case 0x005C: case 0x005E: { // ADD_INT_*_TO_INT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->u += m_params[0].u;
		return 0;
	}
	case 0x000C: case 0x000E: // SUB_VAL_FROM_INT_VAR / LVAR
	case 0x0060: case 0x0062: case 0x0064: case 0x0066: { // SUB_INT_*_FROM_INT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->u -= m_params[0].u;
		return 0;
	}
	case 0x0010: case 0x0012: // MULT_INT_*_BY_VAL
	case 0x0068: case 0x006A: case 0x006C: case 0x006E: { // MULT_INT_*_BY_INT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->u *= m_params[0].u;
		return 0;
	}
	case 0x0014: case 0x0016: // DIV_INT_*_BY_VAL
	case 0x0070: case 0x0072: case 0x0074: case 0x0076: { // DIV_INT_*_BY_INT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst && m_params[0].i && !(dst->i == INT32_MIN && m_params[0].i == -1)) dst->i /= m_params[0].i;
		return 0;
	}
	case 0x0094: case 0x0095: { // ABS_VAR_INT / ABS_LVAR_INT
		Param* dst = varPtr(t, 4);
		if (dst && dst->i < 0) dst->u = 0u - dst->u;
		return 0;
	}

	// --- Float Arithmetic ---------------------------------------------------
	case 0x0009: case 0x000B: // ADD_VAL_TO_FLOAT_VAR / LVAR
	case 0x0059: case 0x005B: case 0x005D: case 0x005F: { // ADD_FLOAT_*_TO_FLOAT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f += m_params[0].f;
		return 0;
	}
	case 0x000D: case 0x000F: // SUB_VAL_FROM_FLOAT_VAR / LVAR
	case 0x0061: case 0x0063: case 0x0065: case 0x0067: { // SUB_FLOAT_*_FROM_FLOAT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f -= m_params[0].f;
		return 0;
	}
	case 0x0011: case 0x0013: // MULT_FLOAT_*_BY_VAL
	case 0x0069: case 0x006B: case 0x006D: case 0x006F: { // MULT_FLOAT_*_BY_FLOAT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f *= m_params[0].f;
		return 0;
	}
	case 0x0015: case 0x0017: // DIV_FLOAT_*_BY_VAL
	case 0x0071: case 0x0073: case 0x0075: case 0x0077: { // DIV_FLOAT_*_BY_FLOAT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst && m_params[0].f != 0.0f) dst->f /= m_params[0].f;
		return 0;
	}
	case 0x0078: case 0x0079: case 0x007A: case 0x007B: case 0x007C: case 0x007D: { // ADD_TIMED_FLOAT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f += m_params[0].f * m_objectStep;
		return 0;
	}
	case 0x007E: case 0x007F: case 0x0080: case 0x0081: case 0x0082: case 0x0083: { // SUB_TIMED_FLOAT
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		if (dst) dst->f -= m_params[0].f * m_objectStep;
		return 0;
	}
	case 0x0096: case 0x0097: { // ABS_VAR_FLOAT / ABS_LVAR_FLOAT
		Param* dst = varPtr(t, 4);
		if (dst) dst->f = fabsf(dst->f);
		return 0;
	}

	// --- Comparisons (Int & Float) ------------------------------------------
	case 0x04B0: case 0x04B1: case 0x04B2: case 0x04B3: // integer constant variants, operands in bytecode order
	case 0x0018: case 0x0019: case 0x001A: case 0x001B:
	case 0x001C: case 0x001D: case 0x001E: case 0x001F: // IS_INT_*_GREATER_THAN_*
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].i > m_params[1].i);
		return 0;
	case 0x0020: case 0x0021: case 0x0022: case 0x0023:
	case 0x0024: case 0x0025: case 0x0026: case 0x0027: // IS_FLOAT_*_GREATER_THAN_*
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].f > m_params[1].f);
		return 0;
	case 0x04B4: case 0x04B5: case 0x04B6: case 0x04B7: // integer constant variants, operands in bytecode order
	case 0x0028: case 0x0029: case 0x002A: case 0x002B:
	case 0x002C: case 0x002D: case 0x002E: case 0x002F: // IS_INT_*_GREATER_OR_EQUAL_*
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].i >= m_params[1].i);
		return 0;
	case 0x0030: case 0x0031: case 0x0032: case 0x0033:
	case 0x0034: case 0x0035: case 0x0036: case 0x0037: // IS_FLOAT_*_GREATER_OR_EQUAL_*
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].f >= m_params[1].f);
		return 0;
	case 0x07D6: // IS_INT_LVAR_EQUAL_TO_INT_VAR
	case 0x0038: case 0x0039: case 0x003A: case 0x003B: case 0x003C: // IS_INT_*_EQUAL_*
	case 0x04A3: case 0x04A4: // IS_INT_VAR/LVAR_EQUAL_TO_CONSTANT
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].i == m_params[1].i);
		return 0;
	case 0x07D7: // IS_FLOAT_LVAR_EQUAL_TO_FLOAT_VAR
	case 0x0042: case 0x0043: case 0x0044: case 0x0045: case 0x0046: // IS_FLOAT_*_EQUAL_*
		collectParams(t, 2);
		updateCompareFlag(t, m_params[0].f == m_params[1].f);
		return 0;

	// --- Bitwise Var Ops (0x08B4..0x08C5) -----------------------------------
	case 0x08B4: case 0x08B5: case 0x08B6:
	case 0x08B7: case 0x08B8: case 0x08B9: { // IS_*_VAR_BIT_SET_*
		collectParams(t, 2);
		const int bit = m_params[1].i;
		const bool set = bit >= 0 && bit < 32 && ((m_params[0].u >> bit) & 1u) != 0;
		updateCompareFlag(t, set);
		return 0;
	}
	case 0x08BA: case 0x08BB: case 0x08BC:
	case 0x08BD: case 0x08BE: case 0x08BF: { // SET_*_VAR_BIT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		const int bit = m_params[0].i;
		if (dst && bit >= 0 && bit < 32) dst->u |= (1u << bit);
		return 0;
	}
	case 0x08C0: case 0x08C1: case 0x08C2:
	case 0x08C3: case 0x08C4: case 0x08C5: { // CLEAR_*_VAR_BIT_*
		Param* dst = varPtr(t, 4);
		collectParams(t, 1);
		const int bit = m_params[0].i;
		if (dst && bit >= 0 && bit < 32) dst->u &= ~(1u << bit);
		return 0;
	}

	// --- Text Label Operations ----------------------------------------------
	case 0x05B6: { // SAVE_STRING_TO_DEBUG_FILE uses a raw 128-byte field
		char message[129] = {};
		if (!readBytes(t.ip, message, 128, t.codeSlot())) { t.faulted = true; return 2; }
		t.ip += 128;
		if (m_host) m_host->debugString(message);
		return 0;
	}
	case 0x098B: // STRING_CAT16
	case 0x098C: { // STRING_CAT8
		const unsigned width=op==0x098B ? 16 : 8;
		// Read both operands before writing, including when the destination aliases one.
		char a[17],b[17];
		readTextLabel(t,a,width+1);
		readTextLabel(t,b,width+1);
		if (t.faulted) return 2;
		auto* dst=varPtr(t,width);
		if (t.faulted) return 2;
		if (dst) {
			const unsigned first=strlen(a), second=strlen(b);
			char result[16]{};
			memcpy(result,a,first);
			memcpy(result+first,b,second<width-first ? second : width-first);
			memcpy(dst,result,width);
		}
		return 0;
	}
	case 0x05A9: case 0x05AA: { // SET_VAR/LVAR_TEXT_LABEL (8 bytes)
		Param* dst = varPtr(t, 8);
		char src[16];
		readTextLabel(t, src, sizeof src);
		if (dst) {
			memset(dst, 0, 8);
			memcpy(dst, src, 8);
		}
		return 0;
	}
	case 0x06D1: case 0x06D2: { // SET_VAR/LVAR_TEXT_LABEL16 (16 bytes)
		Param* dst = varPtr(t, 16);
		char src[24];
		readTextLabel(t, src, sizeof src);
		if (dst) {
			memset(dst, 0, 16);
			memcpy(dst, src, 16);
		}
		return 0;
	}
	case 0x0844: case 0x0845: case 0x0846: case 0x0847: { // IS_*_TEXT_LABEL*_EMPTY
		char s[24];
		readTextLabel(t, s, sizeof s);
		updateCompareFlag(t, s[0] == '\0');
		return 0;
	}
	case 0x08F9: case 0x08FA: // Compare global/local 16-byte labels
	case 0x05AD: case 0x05AE: { // IS_*_TEXT_LABEL*_EQUAL_TO_*
		char a[24], b[24];
		readTextLabel(t, a, sizeof a);
		readTextLabel(t, b, sizeof b);
		updateCompareFlag(t, strcmp(a, b) == 0);
		return 0;
	}

	// --- Math & Random ------------------------------------------------------
	case 0x0098: // GENERATE_RANDOM_FLOAT, 15 random bits and an exclusive upper bound
		storeGlobalOrLocalFloat(nextRand() * (1.f / 32768.f));
		return 0;
	case 0x0099: { // GENERATE_RANDOM_INT var
		storeGlobalOrLocalInt((int32_t)nextRand());
		return 0;
	}
	case 0x01FB: { // SQRT float -> var
		collectParams(t, 1);
		storeGlobalOrLocalFloat(m_params[0].f > 0.0f ? sqrtf(m_params[0].f) : 0.0f);
		return 0;
	}
	case 0x0208: { // GENERATE_RANDOM_FLOAT_IN_RANGE lo hi -> var
		collectParams(t, 2);
		const float r = (float)nextRand() * (1.0f / 32767.0f);
		storeGlobalOrLocalFloat(m_params[0].f + (m_params[1].f - m_params[0].f) * r);
		return 0;
	}
	case 0x0209: { // GENERATE_RANDOM_INT_IN_RANGE lo hi -> var
		collectParams(t, 2);
		const int32_t lo = m_params[0].i, hi = m_params[1].i;
		const uint32_t span = uint32_t(hi) - uint32_t(lo);
		const int32_t val = hi > lo ? lo + (int32_t)(nextRand() % span) : lo;
		storeGlobalOrLocalInt(val);
		return 0;
	}
	case 0x0424: // ARE_MEASUREMENTS_IN_METRES, American English uses feet
		updateCompareFlag(t,m_host && m_host->language()!=0);
		return 0;
	case 0x0425: // CONVERT_METRES_TO_FEET
	case 0x042D: { // CONVERT_METRES_TO_FEET_INT
		collectParams(t,1);
		if (t.faulted) return 2;
		if (op==0x0425) storeGlobalOrLocalFloat(m_params[0].f / .3048f);
		else {
			// Exact ratio, truncated towards zero. Avoid overflowing a signed intermediate.
			const int64_t feet = (int64_t)m_params[0].i * 1250 / 381;
			storeGlobalOrLocalInt(feet>INT32_MAX ? INT32_MAX : feet<INT32_MIN ? INT32_MIN : (int32_t)feet);
		}
		return 0;
	}
	case 0x05A4: { // GET_ANGLE_BETWEEN_2D_VECTORS
		collectParams(t,4);
		if (t.faulted) return 2;
		const float x=m_params[0].f, y=m_params[1].f, u=m_params[2].f, v=m_params[3].f;
		const float dot=x*u+y*v, cross=x*v-y*u;
		storeGlobalOrLocalFloat(dot==0 && cross==0 ? 0.f : atan2f(fabsf(cross),dot)*RAD_TO_DEG);
		return 0;
	}
	case 0x05A5: { // DO_2D_RECTANGLES_COLLIDE, centres and full sizes
		collectParams(t,8);
		if (t.faulted) return 2;
		auto overlap=[&](int i) {
			return 2.f*fabsf(m_params[i].f-m_params[i+4].f) <=
			       fabsf(m_params[i+2].f)+fabsf(m_params[i+6].f);
		};
		updateCompareFlag(t,overlap(0) && overlap(1));
		return 0;
	}
	case 0x05B0: { // GET_2D_LINES_INTERSECT_POINT
		collectParams(t,8);
		if (t.faulted) return 2;
		const float x=m_params[0].f, y=m_params[1].f;
		const float dx=m_params[2].f-x, dy=m_params[3].f-y;
		const float qx=m_params[4].f-x, qy=m_params[5].f-y;
		const float sx=m_params[6].f-m_params[4].f, sy=m_params[7].f-m_params[5].f;
		const float det=dx*sy-dy*sx;
		// Test both segment parameters before dividing. Parallel lines have no unique hit.
		auto within=[det](float n) { return det>0 ? n>=0 && n<=det : n<=0 && n>=det; };
		const float n=qx*sy-qy*sx;
		const bool hit=det!=0 && within(n) && within(qx*dy-qy*dx);
		const float fraction=hit ? n/det : 0.f;
		m_params[0].f=hit ? x+fraction*dx : -1000000.f;
		m_params[1].f=hit ? y+fraction*dy : -1000000.f;
		storeParams(t,2);
		updateCompareFlag(t,hit);
		return 0;
	}
	case 0x0604: // GET_HEADING_FROM_VECTOR_2D
	case 0x0656: { // LIMIT_ANGLE
		collectParams(t,op==0x0604 ? 2 : 1);
		if (t.faulted) return 2;
		const float x=m_params[0].f;
		float angle;
		if (op==0x0656) angle=fmodf(x,360.f);
		else {
			const float y=m_params[1].f;
			angle=x==0 && y==0 ? 0.f : atan2f(-x,y)*RAD_TO_DEG;
		}
		if (angle<0) angle+=360.f;
		storeGlobalOrLocalFloat(angle>=360.f ? 0.f : angle);
		return 0;
	}
	case 0x02F6: { // SIN deg -> var
		collectParams(t, 1);
		storeGlobalOrLocalFloat(sinf(m_params[0].f * DEG_TO_RAD));
		return 0;
	}
	case 0x02F7: { // COS deg -> var
		collectParams(t, 1);
		storeGlobalOrLocalFloat(cosf(m_params[0].f * DEG_TO_RAD));
		return 0;
	}
	case 0x0509: { // GET_DISTANCE_BETWEEN_COORDS_2D x1 y1 x2 y2 -> var
		collectParams(t, 4);
		const float dx = m_params[2].f - m_params[0].f;
		const float dy = m_params[3].f - m_params[1].f;
		storeGlobalOrLocalFloat(sqrtf(dx * dx + dy * dy));
		return 0;
	}
	case 0x050A: { // GET_DISTANCE_BETWEEN_COORDS_3D x1 y1 z1 x2 y2 z2 -> var
		collectParams(t, 6);
		const float dx = m_params[3].f - m_params[0].f;
		const float dy = m_params[4].f - m_params[1].f;
		const float dz = m_params[5].f - m_params[2].f;
		storeGlobalOrLocalFloat(sqrtf(dx * dx + dy * dy + dz * dz));
		return 0;
	}

	// --- Player & Character -------------------------------------------------
	case 0x09F8: { // DO_WEAPON_STUFF_AT_START_OF_2P_GAME
		if (!m_host || m_rules.playerRemoved) return 0;
		auto& inv=m_rules.coop.partner;
		inv={};
		inv.initialized=true;
		for (int i=0;i<Inventory::Slots;++i) {
			const int type=m_host->weaponInSlot(1,i);
			if (type>0 && Inventory::slot(type)==i) inv.give(type,m_host->getCharWeaponAmmo(1,type));
		}
		const int selected=m_host->getCharWeapon(1);
		inv.selected=inv.has(selected) ? selected : 0;
		return 0;
	}
	case 0x06E0: // SET_TWO_PLAYER_CAMERA_MODE
	case 0x06F1: // LIMIT_TWO_PLAYER_DISTANCE
	case 0x06F3: // SET_PLAYER_PLAYER_TARGETTING
	case 0x06FA: // SET_PLAYERS_CAN_BE_IN_SEPARATE_CARS
	case 0x0A3F: { // SET_SCRIPT_COOP_GAME
		collectParams(t,1);
		if (t.faulted) return 2;
		auto& coop=m_rules.coop;
		const bool on=m_params[0].i!=0;
		switch (op) {
		case 0x06E0: coop.camera=on; break;
		case 0x06F1:
			if (isfinite(m_params[0].f) && m_params[0].f>=0) coop.distance=m_params[0].f;
			break;
		case 0x06F3: coop.targeting=on; break;
		case 0x06FA: coop.separateCars=on; break;
		case 0x0A3F: coop.script=on; break;
		}
		return 0;
	}
	case 0x06F2: // RELEASE_TWO_PLAYER_DISTANCE
		m_rules.coop.distance=-1;
		return 0;
	case 0x0A28: { // SET_SWIM_SPEED
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const float speed=m_params[1].f;
		if (!isfinite(speed) || speed<0 || h<=0) return 0;
		auto* c=h==1 ? &m_rules.playerCombat : m_host ? m_host->actorCombat(h) : nullptr;
		if (!c) return 0;
		c->swimRate=1+int(fminf(speed,4.f)*256+.5f);
		if (auto* p=pendingAnim(h); p && p->slide.clip.task==0x07E1) {
			const float rate=c->swimScale()/256.f;
			swimPose(*p,!rate ? 0 : p->swimState>=3 ? p->swimState : rate>1.5f ? 2 : 1,rate);
		}
		return 0;
	}
	case 0x09EB: // PLAYER_TAKE_OFF_GOGGLES
	case 0x09C7: { // SET_PLAYER_MODEL
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].i || m_rules.playerRemoved) return 0;
		const int model=m_params[1].i;
		if (op==0x09EB) m_rules.presentation.vision=Presentation::Normal;
		else if (!model || (model>0 && model<300 && m_host && m_host->modelInArchive(model)))
			m_rules.playerModel=model;
		return 0;
	}
	case 0x06DF: // DELETE_PLAYER
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_params[0].i==1) m_rules.coop={};
		if (!m_params[0].i && !m_rules.playerRemoved) {
			cancelRun(1);
			entityRemoved(Parent::Char,1);
			if (m_host) {
				m_host->detachChar(1);
				m_host->taskClear(1);
				m_host->removePlayer();
			}
			m_rules.playerCombat={};
			m_rules.playerModel=0;
			m_rules.playerRemoved=true;
		}
		return 0;
	case 0x0053: { // CREATE_PLAYER idx x y z -> player index
		collectParams(t,4);
		if (t.faulted) return 2;
		const bool primary=m_params[0].i==0;
		if (primary) {
			m_rules.playerRemoved=false;
			if (m_host) m_host->setPlayerPos(m_params[1].f,m_params[2].f,m_params[3].f);
		}
		storeGlobalOrLocalInt(primary ? 0 : -1);
		return 0;
	}
	case 0x01F5: // GET_PLAYER_CHAR player -> charHandle
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(!m_params[0].i && !m_rules.playerRemoved ? 1 : -1);
		return 0;
	case 0x0256: // IS_PLAYER_PLAYING player
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,!m_params[0].i && !m_rules.playerRemoved && (!m_host || !m_host->isPlayerDead()));
		return 0;
	case 0x0501: // SET_PLAYER_CAN_DO_DRIVE_BY
	case 0x0221: // APPLY_BRAKES_TO_PLAYERS_CAR
	case 0x0330: // SET_PLAYER_NEVER_GETS_TIRED
	case 0x06AF: // DISABLE_PLAYER_SPRINT
	case 0x07CC: // SET_PLAYER_ENTER_CAR_BUTTON
	case 0x082A: // SET_PLAYER_DUCK_BUTTON
	case 0x0881: // SET_PLAYER_FIRE_BUTTON
	case 0x0901: // SET_PLAYER_JUMP_BUTTON
	case 0x0992: { // SET_PLAYER_CYCLE_WEAPON_BUTTON
		collectParams(t, 2);
		if (t.faulted) return 2;
		const bool on = m_params[1].i != 0;
		auto& c = m_rules.controls;
		switch (op) {
		case 0x0501: if (m_params[0].i==0) c.driveBy = on; break;
		case 0x0221: c.brakeCar = on; break;
		case 0x0330: if (!m_params[0].i) c.neverTired = on; break;
		case 0x06AF: c.sprint = !on; break;
		case 0x07CC: c.enterExit = on; break;
		case 0x082A: c.duck = on; break;
		case 0x0881: c.fire = on; break;
		case 0x0901: c.jump = on; break;
		case 0x0992: c.cycle = on; break;
		}
		return 0;
	}
	case 0x0800: // IS_2PLAYER_GAME_GOING_ON
		updateCompareFlag(t, false);
		return 0;
	case 0x046E: { // GIVE_REMOTE_CONTROLLED_MODEL_TO_PLAYER
		collectParams(t,6);
		if (t.faulted) return 2;
		if (!m_host || m_params[0].i!=0) return 0;
		for (int i=1; i<=4; ++i) if (!isfinite(m_params[i].f)) return 0;
		const int car=m_host->createCar(m_params[5].i,m_params[1].f,m_params[2].f,m_params[3].f);
		if (car>0) {
			m_host->setCarHeading(car,m_params[4].f);
			m_host->takeRemote(car,true);
		}
		return 0;
	}
	case 0x0715: // TAKE_REMOTE_CONTROL_OF_CAR
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && !m_params[0].i && !m_host->isCarDead(m_params[1].i))
			m_host->takeRemote(m_params[1].i,false);
		return 0;
	case 0x0484: // GET_REMOTE_CONTROLLED_CAR
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host && !m_params[0].i ? m_host->remoteCar() : 0);
		return 0;
	case 0x04DB: // REMOVE_RC_BUGGY
		if (m_host) m_host->endRemote();
		return 0;
	case 0x048A: // SET_ENABLE_RC_DETONATE
	case 0x04D6: // SET_ENABLE_RC_DETONATE_ON_CONTACT
		collectParams(t,1);
		if (t.faulted) return 2;
		if (op==0x048A) m_rules.controls.rcDetonate=m_params[0].i!=0;
		else m_rules.controls.rcContact=m_params[0].i!=0;
		return 0;
	case 0x055D: // MAKE_PLAYER_FIRE_PROOF
		collectParams(t,2);
		if (t.faulted) return 2;
		if (!m_params[0].i) m_rules.player.set(EntityRules::Fire,m_params[1].i ? EntityRules::Fire : 0);
		return 0;
	case 0x0325: // START_CAR_FIRE
	case 0x0326: { // START_CHAR_FIRE
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		WorldEffects::Slot pos{};
		int result=0;
		if (m_host && h>0 && h<=32767) {
			pos.owner=op==0x0325 ? -h : h;
			if (locateFire(pos)) {
				// CFireManager::StartScriptFire replaces the target's old script handle.
				if (auto* old=effects.attached(pos.owner)) *old={};
				result=effects.start(pos.x,pos.y,pos.z,pos.area,0,op==0x0325 ? 2 : 1);
				if (auto* s=effects.find(result,true)) s->owner=pos.owner;
			}
		}
		storeGlobalOrLocalInt(result);
		return 0;
	}
	case 0x06C3: // GET_NUMBER_OF_FIRES_IN_RANGE
	case 0x0786: { // GET_NUMBER_OF_FIRES_IN_AREA
		const bool sphere=op==0x06C3;
		collectParams(t,sphere ? 4 : 6);
		if (t.faulted) return 2;
		const FireRegion r{m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,
		                   sphere ? 0.f : m_params[4].f,sphere ? 0.f : m_params[5].f,sphere};
		int n=effects.count(r,m_host ? m_host->objectArea() : 0);
		if (m_host) n+=m_host->extraFires(r,effects);
		storeGlobalOrLocalInt(n);
		return 0;
	}
	case 0x03A1: // DRAW_SPHERE
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_host && m_params[3].f>0 && isfinite(m_params[3].f))
			m_host->drawLocation(m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f*.5f);
		return 0;
	case 0x09D9: // USE_DETONATOR
		useDetonator();
		return 0;
	case 0x0541: { // FIRE_HUNTER_GUN
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		ObjectPose pose{};
		if (!m_host || m_host->isCarDead(h) || m_host->carInfo(h).kind!=VehicleInfo::Heli ||
		    !m_host->carPose(h,pose)) return 0;
		float end[3];
		for (int i=0;i<3;++i) end[i]=pose.pos[i]+pose.basis[1][i]*40.f;
		m_host->scriptTrace(pose.pos,end,35,h);
		return 0;
	}
	case 0x058A: // ADD_BIG_GUN_FLASH
	case 0x06BC: { // FIRE_SINGLE_BULLET
		collectParams(t,op==0x058A ? 6 : 7);
		if (t.faulted) return 2;
		float points[6];
		for (int i=0;i<6;++i) {
			points[i]=m_params[i].f;
			if (!(fabsf(points[i])<=16000.f)) return 0;
		}
		if (op==0x058A) {
			if (particles::enabled) effects.flash(points,points+3,m_host ? m_host->objectArea() : 0);
		} else if (m_host) {
			const int value=m_params[6].i;
			m_host->scriptTrace(points,points+3,value>0 ? value : 0,0);
		}
		return 0;
	}
	case 0x020C: // ADD_EXPLOSION
	case 0x0565: // ADD_EXPLOSION_NO_SOUND
	case 0x0948: { // ADD_EXPLOSION_VARIABLE_SHAKE
		collectParams(t,op==0x0948 ? 5 : 4);
		if (t.faulted) return 2;
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
		if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		effects.recordExplosion(x,y,z,m_params[3].i,m_host ? m_host->objectArea() : 0);
		if (!m_host) return 0;
		m_host->typedExplosion(x,y,z,m_params[3].i,op!=0x0565);
		float px,py,pz;
		m_host->getPlayerPos(px,py,pz);
		const float d2=(px-x)*(px-x)+(py-y)*(py-y)+(pz-z)*(pz-z);
		const float strength=op==0x0948 ? m_params[4].f : 1.5f;
		if (strength>0 && d2<1600) {
			auto& fx=m_rules.presentation;
			fx.pattern=1;
			fx.duration=fx.shakeMs=350;
			fx.amplitude=fminf(10,strength)*(1-d2/1600);
		}
		return 0;
	}
	case 0x0356: { // IS_EXPLOSION_IN_AREA
		collectParams(t,7);
		if (t.faulted) return 2;
		const FireRegion box{m_params[1].f,m_params[2].f,m_params[3].f,
		                     m_params[4].f,m_params[5].f,m_params[6].f,false};
		bool hit=false;
		for (const auto& e:effects.explosions)
			if (e.life && e.area==(m_host ? m_host->objectArea() : 0) &&
			    (m_params[0].i==-1 || e.type==m_params[0].i) && box.contains(e.x,e.y,e.z)) { hit=true; break; }
		updateCompareFlag(t,hit);
		return 0;
	}
	case 0x0876: // CREATE_BIRDS
	case 0x08EB: { // ADD_SPARKS
		const bool birds=op==0x0876;
		collectParams(t,birds ? 8 : 7);
		if (t.faulted) return 2;
		if (!particles::enabled || m_params[6].i<=0) return 0;
		for (int i=0;i<6;++i) if (!isfinite(m_params[i].f)) return 0;
		int n=0;
		for (auto& p:effects.puffs) if (!p.life) {
			using Puff=WorldEffects::Puff;
			p={};
			p.area=m_host ? m_host->objectArea() : 0;
			p.alpha=255;
			p.type=birds ? Puff::Bird : Puff::Spray;
			p.life=p.duration=birds ? 4000 : 300+25*n;
			const float side=(n&1 ? -1.f : 1.f)*((n+1)/2);
			const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
			if (birds) p.sprite={x+side*.6f,y,z+.2f*n,.35f,48,48,56};
			else p.sprite={x,y,z,.08f,255,204,64};
			for (int i=0;i<3;++i)
				p.velocity[i]=birds ? (m_params[i+3].f-m_params[i].f)*.25f : m_params[i+3].f;
			if (!birds) { p.velocity[0]+=side; p.velocity[2]+=.4f*n; }
			if (++n==m_params[6].i) break;
		}
		return 0;
	}
	case 0x09B8: { // ADD_BLOOD: world-space spray and one short-lived ground mark
		collectParams(t,8);
		if (t.faulted) return 2;
		if (!particles::enabled || m_params[6].i<=0) return 0;
		for (int i=0;i<6;++i) if (!isfinite(m_params[i].f)) return 0;
		const float x=m_params[0].f, y=m_params[1].f, z=m_params[2].f;
		const int count=m_params[6].i>3 ? 3 : m_params[6].i;
		int n=0;
		for (auto& p:effects.puffs) if (!p.life) {
			using Puff=WorldEffects::Puff;
			p={};
			p.area=m_host ? m_host->objectArea() : 0;
			p.alpha=224;
			p.sprite={x,y,z,.18f,185,12,8};
			if (n==count) {
				p.type=Puff::Stain;
				p.sprite.z=(m_host ? m_host->getGroundZ(x,y,z) : z)+.03f;
				p.sprite.size=.15f+.07f*count;
				p.life=p.duration=1600;
				break;
			}
			p.type=Puff::Spray;
			p.life=p.duration=240+40*n;
			for (int i=0;i<3;++i) p.velocity[i]=m_params[i+3].f;
			p.velocity[0]+=(n==1 ? .4f : n==2 ? -.4f : 0.f);
			p.velocity[2]+=.3f*n;
			++n;
		}
		return 0;
	}
	case 0x095C: { // ADD_SMOKE_PARTICLE
		collectParams(t,12);
		if (t.faulted) return 2;
		if (!particles::enabled) return 0;
		for (int i=0; i<12; ++i) if (!isfinite(m_params[i].f)) return 0;
		if (m_params[9].f<=0 || m_params[10].f<=0 || m_params[11].f<=0) return 0;
		auto channel=[](float v) { return uint8_t(v<=0 ? 0 : v>=1 ? 255 : v*255); };
		for (auto& p:effects.puffs) if (!p.life) {
			p.type=WorldEffects::Puff::Smoke;
			p.sprite={m_params[0].f,m_params[1].f,m_params[2].f,fminf(8,m_params[10].f),
			          channel(m_params[6].f),channel(m_params[7].f),channel(m_params[8].f)};
			for (int i=0;i<3;++i) p.velocity[i]=m_params[i+3].f;
			p.alpha=channel(m_params[9].f);
			p.area=m_host ? m_host->objectArea() : 0;
			p.life=p.duration=uint16_t(fmaxf(1,fminf(5,m_params[11].f)*1000));
			break;
		}
		return 0;
	}
	case 0x016F: // DRAW_SHADOW
	case 0x09E5: // DRAW_LIGHT_WITH_RANGE
	case 0x024F: // DRAW_CORONA
	case 0x04D5: { // DRAW_WEAPONSHOP_CORONA
		const bool shadow=op==0x016F, light=op==0x09E5;
		collectParams(t,shadow ? 10 : light ? 7 : 9);
		if (t.faulted) return 2;
		const int start=shadow ? 1 : 0, color=shadow ? 7 : light ? 3 : 6;
		const float size=m_params[shadow ? 5 : light ? 6 : 3].f;
		if (!(size>0) || !isfinite(size)) return 0;
		for (int i=start;i<start+3;++i) if (!isfinite(m_params[i].f)) return 0;
		auto rgb=[](int v) { return uint8_t(v<0 ? 0 : v>255 ? 255 : v); };
		WorldEffects::Corona c{m_params[start].f,m_params[start+1].f,m_params[start+2].f,
			fminf(8.f,size),rgb(m_params[color].i),rgb(m_params[color+1].i),rgb(m_params[color+2].i)};
		if (shadow) {
			if (effects.shadowCount>=4 || !isfinite(m_params[4].f) || m_params[6].i<=0) return 0;
			if (m_host) c.z=m_host->getGroundZ(c.x,c.y,c.z);
			effects.shadows[effects.shadowCount++]={c,m_params[4].f,rgb(m_params[6].i),rgb(m_params[0].i)}; // DrawShadow takes radians.
		} else if (op==0x024F) {
			if (effects.fadeCount>=8) return 0;
			auto& f=effects.fades[effects.fadeCount++];
			f.sprite=c;
			f.area=m_host ? m_host->objectArea() : 0;
			f.alpha=rgb(f.alpha+32);
		} else if (effects.coronaCount<8) effects.coronas[effects.coronaCount++]=c;
		return 0;
	}
	case 0x02CF: // START_SCRIPT_FIRE
		collectParams(t,5);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(effects.start(m_params[0].f,m_params[1].f,m_params[2].f,
			m_host ? m_host->objectArea() : 0,m_params[3].i,m_params[4].i));
		return 0;
	case 0x02D0: // IS_SCRIPT_FIRE_EXTINGUISHED
	case 0x02D1: // REMOVE_SCRIPT_FIRE
	case 0x0973: // DOES_SCRIPT_FIRE_EXIST
	case 0x06F5: { // GET_SCRIPT_FIRE_COORDS
		collectParams(t,1);
		if (t.faulted) return 2;
		auto* s = effects.find(m_params[0].i,true);
		if (op == 0x06F5) {
			m_params[0].f = s ? s->x : 0;
			m_params[1].f = s ? s->y : 0;
			m_params[2].f = s ? s->z : 0;
			storeParams(t,3);
		} else if (op == 0x02D1) {
			if (s) *s = {};
		} else updateCompareFlag(t,s && (op == 0x0973 || !s->playing));
		return 0;
	}
	case 0x031A: // REMOVE_ALL_SCRIPT_FIRES
	case 0x0986: // CLEAR_ALL_SCRIPT_FIRE_FLAGS
		effects.clearFires(op == 0x0986);
		return 0;
	case 0x0828: { // SET_MAX_FIRE_GENERATIONS
		collectParams(t,1);
		if (t.faulted) return 2;
		const int n = m_params[0].i;
		effects.limit = n < 0 ? 0 : n > 255 ? 255 : n;
		return 0;
	}
	case 0x0980: // EXTINGUISH_FIRE_AT_POINT
		collectParams(t,4);
		if (t.faulted) return 2;
		effects.extinguish(m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,
		                   m_host ? m_host->objectArea() : 0);
		if (m_host) m_host->extinguishFires({m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,0,0,true});
		return 0;
	case 0x0669: case 0x066A: // CREATE_FX_SYSTEM_ON_CHAR[_WITH_DIRECTION]
	case 0x066B: case 0x066C: // CREATE_FX_SYSTEM_ON_CAR[_WITH_DIRECTION]
	case 0x066D: case 0x066E: { // CREATE_FX_SYSTEM_ON_OBJECT[_WITH_DIRECTION]
		char name[32]{};
		readTextLabel(t,name,sizeof name);
		if (t.faulted) return 2;
		const bool directed=!(op&1);
		collectParams(t,directed ? 8 : 5);
		if (t.faulted) return 2;
		int h=effects.create(name,0,0,0,0,m_params[directed ? 7 : 4].i!=0);
		if (auto* slot=effects.find(h,false)) {
			const int i=(h&31)-WorldEffects::Count;
			auto& b=effects.bindings[i];
			b.parent=op<=0x066A ? Parent::Char : op<=0x066C ? Parent::Car : Parent::Object;
			b.owner=m_params[0].i;
			for (int j=0;j<3;++j) {
				b.offset[j]=m_params[j+1].f;
				if (directed) b.direction[j]=m_params[j+4].f;
			}
			if (!locateParticle(i)) { *slot={}; h=0; }
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x0883: { // ATTACH_FX_SYSTEM_TO_CHAR_BONE
		collectParams(t,3);
		if (t.faulted) return 2;
		if (auto* slot=effects.find(m_params[0].i,false)) {
			const int i=(slot->handle&31)-WorldEffects::Count;
			auto& b=effects.bindings[i];
			const auto old=b;
			b.parent=Parent::Char;
			b.owner=m_params[1].i;
			b.bone=m_params[2].i;
			if (!locateParticle(i)) b=old;
		}
		return 0;
	}
	case 0x064B: { // CREATE_FX_SYSTEM
		char name[32]{};
		readTextLabel(t,name,sizeof name);
		if (t.faulted) return 2;
		collectParams(t,4);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(effects.create(name,m_params[0].f,m_params[1].f,m_params[2].f,
			m_host ? m_host->objectArea() : 0,m_params[3].i != 0));
		return 0;
	}
	case 0x064C: // PLAY_FX_SYSTEM
	case 0x064E: // STOP_FX_SYSTEM
	case 0x064F: // PLAY_AND_KILL_FX_SYSTEM
	case 0x0650: // KILL_FX_SYSTEM
	case 0x0976: { // KILL_FX_SYSTEM_NOW
		collectParams(t,1);
		if (t.faulted) return 2;
		auto* s = effects.find(m_params[0].i,false);
		if (!s) return 0;
		if (op == 0x0976) *s = {};
		else if (op == 0x064C || op == 0x064F) {
			s->playing = true;
			s->remaining = 0;
			if (op == 0x064F) { s->handle = 0; s->remaining = 1200; }
		} else {
			if (s->playing) s->remaining = 300;
			s->playing = false;
			if (op == 0x0650) {
				s->handle = 0;
				if (!s->remaining) *s = {};
			}
		}
		return 0;
	}
	case 0x0776: // REQUEST_IPL
	case 0x0777: // REMOVE_IPL
	case 0x0778: { // REMOVE_IPL_DISCREETLY
		char name[32]{};
		readTextLabel(t,name,sizeof name);
		if (!t.faulted && m_host) m_host->setIpl(name,op == 0x0776,op == 0x0778);
		return t.faulted ? 2 : 0;
	}
	case 0x0707: // SKIP_CUTSCENE_START_INTERNAL
		collectParams(t,1);
		if (t.faulted) return 2;
		t.skipLabel = m_params[0].i;
		t.skipArmed = true;
		t.skipDepth = t.stackDepth;
		t.skipInMain = t.inMain;
		return 0;
	case 0x0701: // SKIP_CUTSCENE_END
		t.skipArmed = false;
		return 0;
	case 0x056A: // WAS_CUTSCENE_SKIPPED
	case 0x08D0: // IS_SKIP_CUTSCENE_BUTTON_PRESSED
		updateCompareFlag(t, m_host && (op == 0x056A ? m_host->cutsceneSkipped() : m_host->skipPressed()));
		return 0;
	case 0x0122: // IS_PLAYER_PRESSING_HORN
	case 0x0241: // IS_PLAYER_IN_REMOTE_MODE
	case 0x03EE: // CAN_PLAYER_START_MISSION
	case 0x04AD: // IS_CHAR_IN_WATER
	case 0x0965: // IS_CHAR_SWIMMING
	case 0x09DE: // IS_CHAR_GETTING_IN_TO_A_CAR
	case 0x09E7: // IS_PLAYER_CONTROL_ON
	case 0x0A29: { // IS_PLAYER_CLIMBING
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int actor = m_params[0].i;
		bool result = false;
		if (m_host) switch (op) {
		case 0x0122: result = m_host->playerHorn(); break;
		case 0x0241: result = m_host->playerRemote(); break;
		case 0x03EE: result = !m_rules.playerRemoved && m_host->playerControlOn() && !m_rules.playerFrozen &&
		                      !m_host->mountFor(1) && m_host->canStartMission(); break;
		case 0x04AD: result = m_host->charInWater(actor); break;
		case 0x0965: {
			const auto* p=pendingAnim(actor);
			result=m_host->charSwimming(actor) || (p && p->slide.clip.task==0x07E1 && m_host->charInWater(actor));
			break;
		}
		case 0x09DE: result = m_host->charEnteringCar(actor); break;
		case 0x09E7: result = !m_rules.playerRemoved && m_host->playerControlOn(); break;
		case 0x0A29: result = m_host->playerClimbing(); break;
		}
		updateCompareFlag(t, result);
		return 0;
	}
	case 0x01B4: // SET_PLAYER_CONTROL player on
		collectParams(t, 2);
		if (m_host && !t.faulted) m_host->setPlayerControl(m_params[1].i != 0);
		return 0;
	case 0x0464: case 0x04F4: case 0x06A7: { // ATTACH_CHAR_TO_CAR / OBJECT / BIKE
		collectParams(t, op == 0x06A7 ? 9 : 8);
		if (t.faulted) return 2;
		const float offset[] = {m_params[2].f, m_params[3].f, m_params[4].f};
		const int actor=m_params[0].i;
		const float pitch=op==0x06A7 ? m_params[7].f : 90.f;
		if (m_host && isfinite(pitch) && !m_host->charInAnyCar(actor) &&
		    m_host->attachChar(actor, op == 0x04F4 ? Parent::Object : Parent::Car,
		                       m_params[1].i, offset, m_params[5].i, m_params[6].f)) {
			cancelRun(actor);
			if (op!=0x04F4) m_host->armMount(actor,m_params[op==0x06A7 ? 8 : 7].i,pitch);
		}
		return 0;
	}
	case 0x0465: // DETACH_CHAR_FROM_CAR
		collectParams(t, 1);
		if (m_host && !t.faulted) {
			m_host->updateAttachments();
			m_host->detachChar(m_params[0].i);
		}
		return 0;
	case 0x0887: { // SET_HEADING_LIMIT_FOR_ATTACHED_CHAR
		collectParams(t, 3);
		if (t.faulted) return 2;
		auto* m = m_host ? m_host->mountFor(m_params[0].i) : nullptr;
		if (m && (unsigned)m_params[1].i < 4 && isfinite(m_params[2].f)) {
			m->facing = m_params[1].i * 90.f;
			m->range = fminf(fabsf(m_params[2].f), 180.f);
			m->turning=false;
			m->turn = 0;
			m_host->updateAttachments();
		}
		return 0;
	}
	case 0x0A32: case 0x0A33: { // IS_CHAR_ATTACHED_TO_ANY_CAR / STORE_CAR_CHAR_IS_ATTACHED_TO_NO_SAVE
		collectParams(t, 1);
		if (t.faulted) return 2;
		const auto* m = m_host ? m_host->mountFor(m_params[0].i) : nullptr;
		const int car = m && m->kind == Parent::Car ? m->handle : 0;
		if (op == 0x0A32) updateCompareFlag(t, car != 0);
		else storeGlobalOrLocalInt(car);
		return 0;
	}
	case 0x0A1B: // IS_CHAR_TOUCHING_CHAR
		collectParams(t,2);
		if (t.faulted) return 2;
		updateCompareFlag(t,touchingActors(m_params[0].i,m_params[1].i));
		return 0;
	case 0x06FF: { // ARE_ANY_CHARS_NEAR_CHAR
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const float r=m_params[1].f;
		updateCompareFlag(t,m_host && r>=0 && isfinite(r) && m_host->doesCharExist(h) && m_host->charsNear(h,r));
		return 0;
	}
	case 0x0819: // GET_CHAR_HEIGHT_ABOVE_GROUND
	case 0x089F: // GET_PED_TYPE
	case 0x0966: { // GET_CHAR_SWIM_STATE
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const bool valid=m_host && m_host->doesCharExist(h);
		if (op==0x089F) storeGlobalOrLocalInt(valid ? m_host->actorType(h) : -1);
		else if (op==0x0966) {
			const auto* p=pendingAnim(h);
			storeGlobalOrLocalInt(!valid ? 0 : p && p->slide.clip.task==0x07E1 ? p->swimState : m_host->swimState(h));
		}
		else {
			float x,y,z,height=0;
			if (valid && world::visibleInArea(m_host->charArea(h),m_host->objectArea()) && m_host->getCharPos(h,x,y,z))
				height=fmaxf(0,z-m_host->getGroundZ(x,y,z));
			storeGlobalOrLocalFloat(height);
		}
		return 0;
	}
	case 0x083C: // SET_CHAR_VELOCITY
	case 0x083E: { // SET_CHAR_ROTATION
		collectParams(t,4);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (!m_host || !m_host->doesCharExist(h)) return 0;
		float v[]={m_params[1].f,m_params[2].f,m_params[3].f};
		for (float& value:v) {
			if (!isfinite(value)) return 0;
			value=op==0x083E ? remainderf(value,360.f) : fmaxf(-200.f,fminf(value,200.f));
		}
		if (op==0x083E) {
			if (h==1) { m_rules.playerTiltX=v[0]; m_rules.playerTiltY=v[1]; }
			m_host->setCharRotation(h,v[0],v[1],v[2]);
		}
		else if (!m_host->charInAnyCar(h) && !m_host->mountFor(h)) m_host->setCharVelocity(h,v);
		return 0;
	}
	case 0x083D: // GET_CHAR_VELOCITY
	case 0x0889: { // GET_DEAD_CHAR_COORDINATES
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		float v[3]{};
		if (m_host && m_host->doesCharExist(h)) {
			if (op==0x083D) m_host->charVelocity(h,v);
			else if (!m_host->bodyPosition(h,v[0],v[1],v[2])) v[0]=v[1]=v[2]=0;
		}
		for (int k=0;k<3;++k) m_params[k].f=v[k];
		storeParams(t,3);
		return 0;
	}
	case 0x00A0: { // GET_CHAR_COORDINATES char -> x y z
		collectParams(t, 1);
		float x = 0, y = 0, z = 0;
		if (m_host) m_host->getCharPos(m_params[0].i, x, y, z);
		m_params[0].f = x; m_params[1].f = y; m_params[2].f = z;
		storeParams(t, 3);
		return 0;
	}
	case 0x03A3: // IS_CHAR_MALE
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,m_host && m_host->doesCharExist(m_params[0].i) && m_host->charMale(m_params[0].i));
		return 0;
	case 0x03FE: // SET_CHAR_MONEY
	case 0x0856: { // SET_CHAR_ALLOWED_TO_DUCK
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,n=m_params[1].i;
		if (!m_host || !m_host->doesCharExist(h)) return 0;
		if (op==0x03FE) m_host->setCharMoney(h,n<0 ? 0 : n);
		else if (auto* c=h==1 ? &m_rules.playerCombat : m_host->actorCombat(h)) {
			c->noDuck=!n;
			if (!n) m_host->toggleDuck(h,false);
		}
		return 0;
	}
	case 0x09BC: // SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET
	case 0x08C7: // SET_CHAR_COORDINATES_DONT_WARP_GANG
	case 0x0972: // SET_CHAR_COORDINATES_NO_OFFSET
	case 0x00A1: { // SET_CHAR_COORDINATES
		collectParams(t,4);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const float x=m_params[1].f,y=m_params[2].f,z=m_params[3].f;
		if (!m_host || !isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		if (op!=0x00A1 && !m_host->doesCharExist(h)) return 0;
		const bool centre = op==0x0972 || op==0x09BC;
		if (centre && (fabsf(x)>32767.f || fabsf(y)>32767.f || fabsf(z)>32767.f)) return 0;
		m_host->detachChar(h);
		if (centre) m_host->setCharCentre(h,x,y,z);
		else m_host->setCharPos(h,x,y,z);
		// SET_CHAR_COORDINATES_DONT_WARP_GANG_NO_OFFSET (09BC) moves only
		// the actor or occupied vehicle. 0972 also brings active followers.
		if (op!=0x0972) return 0;
		for (const auto& group : m_groups.entries) {
			if (!group.used || group.leader!=h || !group.size()) continue;
			const float yaw=m_host->getCharHeading(h)*DEG_TO_RAD;
			const float c=cosf(yaw), s=sinf(yaw);
			const float feet=z-(m_host->charInAnyCar(h) ? 0.f : m_host->charLift(h));
			for (int i=0;i<Groups::Capacity;++i) {
				const int actor=group.members[i];
				if (actor<=1 || actor==h || !m_host->doesCharExist(actor) ||
				    m_host->isCharDead(actor) || m_host->charInAnyCar(actor) ||
				    !world::shareArea(m_host->charArea(actor),m_host->charArea(h)) || !m_host->canWarpFollower(actor,h==1 && m_groups.waiting)) continue;
				const float side=(i&1) ? -.8f : .8f, back=.8f*(1+i/2);
				m_host->setCharPos(actor,x+c*side+s*back,y+s*side-c*back,feet);
			}
		}
		return 0;
	}
	case 0x0172: // GET_CHAR_HEADING char -> deg
		collectParams(t, 1);
		storeGlobalOrLocalFloat(m_host ? m_host->getCharHeading(m_params[0].i) : 0.0f);
		return 0;
	case 0x0173: // SET_CHAR_HEADING char deg
		collectParams(t, 2);
		if (m_host) m_host->turnChar(m_params[0].i, m_params[1].f);
		return 0;
	case 0x01C5: // DONT_REMOVE_CHAR
	case 0x034F: // REMOVE_CHAR_ELEGANTLY
	case 0x0825: // SET_HELI_BLADES_FULL_SPEED
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) {
			const int h = m_params[0].i;
			if (op == 0x0825) m_host->spinRotor(h);
			else if (h > 1 && op == 0x01C5) m_host->retainActor(h);
			else if (h > 1) {
				m_groups.detach(h);
				cancelRun(h);
				clearLook(h);
				m_host->retireActor(h);
			}
		}
		return 0;
	case 0x06DB: // DELETE_ALL_TRAINS
		if (m_host) m_host->removeTrains();
		return 0;
	case 0x042B: { // CLEAR_AREA_OF_CHARS
		collectParams(t,6);
		if (t.faulted) return 2;
		float lo[3], hi[3];
		for (int i=0; i<3; ++i) {
			const float a=m_params[i].f, b=m_params[i+3].f;
			lo[i]=a<b?a:b; hi[i]=a<b?b:a;
		}
		if (m_host) m_host->clearPedArea(lo,hi);
		return 0;
	}
	case 0x0337: // SET_CHAR_VISIBLE
	case 0x035F: // ADD_ARMOUR_TO_CHAR
	case 0x060F: // SET_SENSE_RANGE
	case 0x0840: // SET_VEHICLE_AREA_VISIBLE
	case 0x04E0: // SET_CAR_STRAIGHT_LINE_DISTANCE
	case 0x06ED: { // GIVE_VEHICLE_PAINTJOB
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i, n=m_params[1].i;
		if (op == 0x0337 && h == 1) m_rules.hidePlayer = !n;
		else if (m_host) switch (op) {
		case 0x0337: m_host->actorPolicy(h,op,n != 0); break;
		case 0x035F: m_host->addArmour(h,n); break;
		case 0x060F: m_host->senseRange(h,m_params[1].f); break;
		case 0x0840: if (h>0 && world::validArea(n)) m_host->carArea(h,n); break;
		case 0x04E0: m_host->directDistance(h,n); break;
		case 0x06ED: m_host->paintjob(h,n); break;
		}
		return 0;
	}
	case 0x0841: // SELECT_WEAPONS_FOR_VEHICLE
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && m_params[1].u<=255) m_host->selectCarWeapon(m_params[0].i,m_params[1].i);
		return 0;
	case 0x0816: // SET_CHAR_KINDA_STAY_IN_SAME_PLACE
	case 0x0350: // SET_CHAR_STAY_IN_SAME_PLACE
	case 0x0961: // SET_CHAR_KEEP_TASK
	case 0x0428: // SET_CAR_AVOID_LEVEL_TRANSITIONS
	case 0x09B0: // SET_VEHICLE_IS_CONSIDERED_BY_PLAYER
	case 0x0466: // SET_CAR_STAY_IN_FAST_LANE
	case 0x0714: // SET_CAR_STAY_IN_SLOW_LANE
	case 0x073B: // SET_CAR_CAN_GO_AGAINST_TRAFFIC
	case 0x084E: // SET_VEHICLE_CAN_BE_TARGETTED
	case 0x08F2: // VEHICLE_CAN_BE_TARGETTED_BY_HS_MISSILE
	case 0x08F3: // SET_FREEBIES_IN_VEHICLE
	case 0x0A21: // IMPROVE_CAR_BY_CHEATING
	case 0x0A1C: // DISABLE_HELI_AUDIO
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) {
			if (op == 0x0816 || op == 0x0350 || op == 0x0961) m_host->actorPolicy(m_params[0].i,op,m_params[1].i != 0);
			else m_host->carPolicy(m_params[0].i,op,m_params[1].i != 0);
		}
		return 0;
	case 0x00AD: // SET_CAR_CRUISE_SPEED
	case 0x00AE: // SET_CAR_DRIVING_STYLE
		collectParams(t, 2);
		if (!t.faulted && m_host) {
			if (op == 0x00AD) m_host->setCruiseSpeed(m_params[0].i, m_params[1].f);
			else m_host->setDrivingStyle(m_params[0].i, m_params[1].i);
		}
		return 0;
	case 0x0830: { // SET_POOL_TABLE_COORDS
		collectParams(t,6);
		if (t.faulted) return 2;
		auto& table=m_rules.table;
		table={};
		for (int i=0;i<3;++i) {
			const float a=m_params[i].f,b=m_params[i+3].f;
			if (!isfinite(a) || !isfinite(b)) return 0;
			table.lo[i]=a<b ? a : b;
			table.hi[i]=a<b ? b : a;
		}
		table.area=m_host ? m_host->objectArea() : 0;
		table.active=table.hi[0]>table.lo[0] && table.hi[1]>table.lo[1];
		return 0;
	}
	case 0x07A8: // SET_AREA51_SAM_SITE
	case 0x09E4: // SET_AIRCRAFT_CARRIER_SAM_SITE
		collectParams(t,1);
		if (t.faulted) return 2;
		(op==0x07A8 ? m_rules.desertSite : m_rules.carrierSite)=m_params[0].i!=0;
		return 0;
	case 0x0A24: // SET_DISABLE_MILITARY_ZONES
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.militaryDisabled=m_params[0].i!=0;
		return 0;
	case 0x084D: // ACTIVATE_INTERIOR_PEDS
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.interiorPeds=m_params[0].i!=0;
		return 0;
	case 0x09BF: { // SET_FORCE_RANDOM_CAR_MODEL
		collectParams(t,1);
		if (t.faulted) return 2;
		const int id=m_params[0].i;
		m_rules.traffic.forcedModel=-1;
		if (m_host && id>=400 && id<=611) {
			const auto type=m_host->vehicleType(id);
			if (type==vehdata::VEH_CAR || type==vehdata::VEH_MTRUCK || type==vehdata::VEH_QUAD ||
			    type==vehdata::VEH_BIKE || type==vehdata::VEH_BMX) m_rules.traffic.forcedModel=id;
		}
		return 0;
	}
	case 0x085A: { // CREATE_EMERGENCY_SERVICES_CAR
		collectParams(t,4);
		if (t.faulted) return 2;
		const int model=m_params[0].i;
		const float x=m_params[1].f,y=m_params[2].f,z=m_params[3].f;
		updateCompareFlag(t,m_host && TrafficRules::emergencyModel(model) &&
		                  fabsf(x)<=4096 && fabsf(y)<=4096 && fabsf(z)<=4096 &&
		                  m_host->spawnEmergency(model,x,y,z));
		return 0;
	}
	case 0x095D: { // IS_CHAR_STUCK_UNDER_CAR
		collectParams(t,1);
		if (t.faulted) return 2;
		const int actor=m_params[0].i;
		float x,y,z;
		updateCompareFlag(t,m_host && m_host->doesCharExist(actor) && m_host->contactEnabled(Parent::Char,actor) &&
		                  !m_host->charInAnyCar(actor) && world::visibleInArea(m_host->charArea(actor),m_host->objectArea()) &&
		                  m_host->getCharPos(actor,x,y,z) && m_host->underCar(x,y,z));
		return 0;
	}
	case 0x0878: { // SET_VEHICLE_DIRT_LEVEL
		collectParams(t,2);
		if (t.faulted) return 2;
		const float level=m_params[1].f;
		if (m_host && isfinite(level)) m_host->carDirt(m_params[0].i,level<=0 ? 0 : level>=15 ? 15 : int(level+.5f));
		return 0;
	}
	case 0x06EC: { // GET_NUM_AVAILABLE_PAINTJOBS
		collectParams(t,1);
		if (t.faulted) return 2;
		const int model=m_host ? m_host->carInfo(m_params[0].i).model : -1;
		storeGlobalOrLocalInt(paintCount(model));
		return 0;
	}
	case 0x06D0: // SWITCH_EMERGENCY_SERVICES
		collectParams(t, 1);
		if (!t.faulted) m_rules.traffic.emergency = m_params[0].i != 0;
		return 0;
	case 0x0975: // IS_EMERGENCY_SERVICES_VEHICLE
		collectParams(t, 1);
		if (!t.faulted) updateCompareFlag(t, m_host && m_host->emergencyVehicle(m_params[0].i));
		return 0;
	case 0x0732: // SUPPRESS_CAR_MODEL
	case 0x0733: // DONT_SUPPRESS_CAR_MODEL
		collectParams(t, 1);
		if (!t.faulted) m_rules.traffic.suppress(m_params[0].i, op == 0x0732);
		return 0;
	case 0x0734: // DONT_SUPPRESS_ANY_CAR_MODELS
		memset(m_rules.traffic.suppressed, 0, sizeof m_rules.traffic.suppressed);
		return 0;
	case 0x01E7: case 0x01E8: // SWITCH_ROADS_ON / OFF
	case 0x022A: case 0x022B: // SWITCH_PED_ROADS_ON / OFF
	case 0x091D: case 0x091E: { // SWITCH_[PED_]ROADS_BACK_TO_ORIGINAL
		collectParams(t, 6);
		if (t.faulted) return 2;
		float corners[6];
		for (int i = 0; i < 6; ++i) corners[i] = m_params[i].f;
		const bool cars = op == 0x01E7 || op == 0x01E8 || op == 0x091D;
		const auto mode = op >= 0x091D ? PathSwitches::Original :
		                  op == 0x01E8 || op == 0x022B ? PathSwitches::Closed : PathSwitches::Open;
		m_rules.traffic.paths.change(cars, mode, corners);
		return 0;
	}
	case 0x0293: // GET_CONTROLLER_MODE
		storeGlobalOrLocalInt(0); // CLASSIC, fixed DS button layout
		return 0;
	case 0x03AF: // SWITCH_STREAMING
	case 0x0923: // SWITCH_AMBIENT_PLANES
		collectParams(t,1);
		if (t.faulted) return 2;
		(op == 0x03AF ? m_rules.streaming : m_rules.ambientPlanes) = m_params[0].i != 0;
		return 0;
	case 0x00AF: // SET_CAR_MISSION
	case 0x04BD: // MARK_CAR_AS_CONVOY_CAR
	case 0x08C6: { // SET_CHAR_CAN_BE_KNOCKED_OFF_BIKE
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i, n=m_params[1].i;
		if (op==0x08C6) {
			if (h==1) m_rules.stayOnBike=n!=0;
			else if (m_host) m_host->stayOnBike(h,n!=0);
		} else if (m_host) {
			if (op==0x04BD) m_host->convoy(h,n!=0);
			else m_host->carMission(0,h,0,n,0,-1);
		}
		return 0;
	}
	case 0x072C: // SWITCH_COPS_ON_BIKES
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.copsOnBikes=m_params[0].i!=0;
		return 0;
	case 0x04C0: // CREATE_SCRIPT_ROADBLOCK
		collectParams(t,7);
		if (t.faulted) return 2;
		roadblocks().add(m_params[0].f,m_params[1].f,m_params[2].f,
		                       m_params[3].f,m_params[4].f,m_params[5].f,m_params[6].i);
		return 0;
	case 0x04C1: // CLEAR_ALL_SCRIPT_ROADBLOCKS
		roadblocks().clear();
		return 0;
	case 0x0572: // SET_ALL_TAXIS_HAVE_NITRO
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.taxiNitro=m_params[0].i!=0;
		return 0;
	case 0x0216: // SET_TAXI_LIGHTS
	case 0x07EE: // SET_CAR_ALWAYS_CREATE_SKIDS
	case 0x07F5: // CONTROL_CAR_HYDRAULICS
	case 0x07FF: // SET_CAR_HYDRAULICS
	case 0x0803: // DOES_CAR_HAVE_HYDRAULICS
	case 0x081D: // SET_CAR_ENGINE_BROKEN
	case 0x088B: // SET_VEHICLE_AIR_RESISTANCE_MULTIPLIER
	case 0x09E9: // GIVE_NON_PLAYER_CAR_NITRO
	case 0x09FE: // RESET_VEHICLE_HYDRAULICS
	case 0x0A11: // SET_EXTRA_CAR_COLOURS
	case 0x0A12: { // GET_EXTRA_CAR_COLOURS
		const bool single=op==0x0803 || op==0x09E9 || op==0x09FE || op==0x0A12;
		collectParams(t,single ? 1 : op==0x07F5 ? 5 : op==0x0A11 ? 3 : 2);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		auto* mods=m_host && h>0 && h<=MAX_SCRIPT_CARS ? m_host->carMods(h) : nullptr;
		if (mods && (op==0x07FF || op==0x07F5 || op==0x0803 || op==0x09FE)) {
			const auto info=m_host->carInfo(h);
			if (info.kind!=VehicleInfo::Other || (info.handlingFlags&0x40000)) mods=nullptr;
		}
		if (op==0x0803) updateCompareFlag(t,mods && mods->hydraulics());
		else if (op==0x0A12) {
			storeGlobalOrLocalInt(mods ? mods->colour3 : -1);
			storeGlobalOrLocalInt(mods ? mods->colour4 : -1);
		} else if (mods) {
			switch (op) {
			case 0x0216: mods->taxiLight=m_params[1].i!=0; break;
			case 0x07EE:
				mods->forceSkids=m_params[1].i!=0;
				break;
			case 0x07FF:
				mods->setHydraulics(m_params[1].i!=0);
				m_host->wakeCar(h);
				break;
			case 0x07F5:
				if (!mods->hydraulics()) break;
				for (int i=1;i<=4;++i) if (!isfinite(m_params[i].f)) return 0;
				for (int i=0;i<4;++i)
					mods->lift[i]=uint8_t(fminf(1.f,fmaxf(0.f,m_params[i+1].f))*255.f+.5f);
				m_host->wakeCar(h);
				break;
			case 0x09FE:
				if (!mods->hydraulics()) break;
				mods->lower();
				m_host->wakeCar(h);
				break;
			case 0x081D:
				mods->engineBroken=m_params[1].i!=0;
				m_host->wakeCar(h);
				if (mods->engineBroken) m_host->setCarEngineOn(h,false);
				else if (m_host->isPlayerInCar(h) && !m_host->isCarDead(h)) m_host->setCarEngineOn(h,true);
				break;
			case 0x088B:
				if (isfinite(m_params[1].f) && m_params[1].f>=0)
					mods->dragDelta=int(fminf(m_params[1].f,8.f)*256.f+.5f)-256;
				break;
			case 0x09E9:
				if (!m_host->isPlayerInCar(h) && mods->boostTicks<60) mods->boostTicks=60;
				break;
			case 0x0A11:
				if ((unsigned)m_params[1].i<256) mods->colour3=m_params[1].i;
				if ((unsigned)m_params[2].i<256) mods->colour4=m_params[2].i;
				break;
			}
		}
		return 0;
	}
	case 0x096B: // STORE_CAR_MOD_STATE
	case 0x096C: // RESTORE_CAR_MOD_STATE
		if (m_host) for (int h=1; h<=MAX_SCRIPT_CARS; ++h)
			if (auto* mods=m_host->carMods(h)) {
				const bool restore=op==0x096C && mods->hasSave;
				if (restore || op==0x096B) m_host->snapshotPaint(h,restore);
				mods->snapshot(op==0x096C);
				if (restore) m_host->wakeCar(h);
			}
		return 0;
	case 0x06E5: // GET_AVAILABLE_VEHICLE_MOD
	case 0x06E6: // GET_VEHICLE_MOD_TYPE
	case 0x06E7: // ADD_VEHICLE_MOD
	case 0x06E8: // REMOVE_VEHICLE_MOD
	case 0x06E9: // REQUEST_VEHICLE_MOD
	case 0x06EA: // HAS_VEHICLE_MOD_LOADED
	case 0x06EB: { // MARK_VEHICLE_MOD_AS_NO_LONGER_NEEDED
		const bool car=op==0x06E5 || op==0x06E7 || op==0x06E8;
		collectParams(t,car ? 2 : 1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (op==0x06E5) {
			storeGlobalOrLocalInt(m_host ? availableUpgrade(m_host->carInfo(h).model,m_params[1].i) : -1);
			return 0;
		}
		const int model=upgradeId(m_params[car ? 1 : 0].i);
		const int slot=partSlot(model-999);
		if (op==0x06E6) { storeGlobalOrLocalInt(slot); return 0; }
		if (op>=0x06E9) {
			bool loaded=false;
			if (model>=0) {
				const int index=model-1000;
				auto& bits=m_requestedMods[index/8];
				const unsigned mask=1u<<(index%8);
				if (op==0x06E9) bits|=mask;
				if (op==0x06EB) bits&=~mask;
				const int pair=pairedPart(index+1);
				if (op==0x06EA && (bits & mask) && m_host)
					loaded=m_host->upgradeReady(index+1) && (!pair || m_host->upgradeReady(pair));
			}
			if (op==0x06EA) updateCompareFlag(t,loaded);
			return 0;
		}
		if (op==0x06E7) storeGlobalOrLocalInt(fitUpgrade(h,model));
		else if (m_host && slot>=0 && h>0 && h<=MAX_SCRIPT_CARS) {
			auto* mods=m_host->carMods(h);
			if (mods && (mods->fitted[slot]==model-999 || pairedPart(mods->fitted[slot])==model-999)) {
				mods->fitted[slot]=0;
				if (slot==8) mods->boostTicks=0;
				if (slot==9) { mods->lower(); m_host->wakeCar(h); }
			}
		}
		return 0;
	}
	case 0x07A6: { // GET_NEAREST_TAG_POSITION
		collectParams(t,3);
		if (t.faulted) return 2;
		const int16_t* nearest=nullptr;
		float best=INFINITY;
		for (const auto& p : tagXYZ8) {
			const float dx=p[0]*.125f-m_params[0].f,dy=p[1]*.125f-m_params[1].f,dz=p[2]*.125f-m_params[2].f;
			const float d=dx*dx+dy*dy+dz*dz;
			if (d<best) { nearest=p; best=d; }
		}
		for (int i=0;i<3;++i) m_params[i].f=nearest ? nearest[i]*.125f : -4000.f;
		storeParams(t,3);
		return 0;
	}
	case 0x08E1: { // FIND_NUMBER_TAGS_TAGGED
		storeGlobalOrLocalInt(taggedCount(m_tags));
		return 0;
	}
	case 0x0607: // RELEASE_PATH_NODES
		m_rules.pathRequest = {};
		return 0;
	case 0x0606: // LOAD_PATH_NODES_IN_AREA
	case 0x0702: // GET_PERCENTAGE_TAGGED_IN_AREA
	case 0x0703: { // SET_TAG_STATUS_IN_AREA
		collectParams(t,op == 0x0703 ? 5 : 4);
		if (t.faulted) return 2;
		const float x1=m_params[0].f,y1=m_params[1].f,x2=m_params[2].f,y2=m_params[3].f;
		PathRequest box{x1<x2?x1:x2,y1<y2?y1:y2,x1<x2?x2:x1,y1<y2?y2:y1,true};
		if (op == 0x0606) { m_rules.pathRequest = box; return 0; }
		int count=0,total=0;
		for (unsigned i=0; i<sizeof m_tags.alpha; ++i) {
			if (!box.contains(tagXYZ8[i][0]*.125f,tagXYZ8[i][1]*.125f)) continue;
			if (op == 0x0703) {
				const int value=m_params[4].i;
				// Stock SWEET1 uses 1 to mark the demonstration complete.
				m_tags.alpha[i]=value<=0 ? 0 : value==1 || value>=100 ? 255 : (value*(TaggedThreshold+1)+99)/100;
			}
			++count;
			if (m_tags.alpha[i]>TaggedThreshold) total+=100;
		}
		if (op == 0x0702) storeGlobalOrLocalInt(count ? total/count : 0);
		return 0;
	}
	case 0x07E4: { // GET_MODEL_DIMENSIONS
		collectParams(t,1);
		if (t.faulted) return 2;
		const int id=m_params[0].i;
		float box[6]{};
		if (id>=400 && id<=611 && id!=594) {
			for (int i=0; i<6; ++i) box[i]=vehicleBounds256[id-400][i]/256.f;
		} else if (m_host) m_host->modelBounds(id,box);
		for (int i=0; i<6; ++i) m_params[i].f=box[i];
		storeParams(t,6);
		return 0;
	}
	case 0x038A: { // IS_POINT_OBSCURED_BY_A_MISSION_ENTITY
		collectParams(t,6);
		if (t.faulted) return 2;
		float pos[3], radius[3];
		for (int i=0; i<3; ++i) { pos[i]=m_params[i].f; radius[i]=fabsf(m_params[i+3].f); }
		updateCompareFlag(t,m_host && m_host->missionObstruction(pos,radius));
		return 0;
	}
	case 0x0506: // SET_CAR_MODEL_COMPONENTS
		collectParams(t,3);
		if (t.faulted) return 2;
		extras() = {m_params[0].i,m_params[1].i,m_params[2].i};
		return 0;
	case 0x0771: return customPlate(t,true); // CUSTOM_PLATE_DESIGN_FOR_NEXT_CAR

	case 0x078A: // GET_TRAIN_CARRIAGE
	case 0x08E6: { // SET_PLANE_UNDERCARRIAGE_UP
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,n=m_params[1].i;
		if (op == 0x078A) storeGlobalOrLocalInt(m_host ? m_host->carriage(h,n) : -1);
		else if (m_host) m_host->landingGear(h,n != 0);
		return 0;
	}
	case 0x04D2: // PLANE_GOTO_COORDS
	case 0x070F: // PLANE_FLY_IN_DIRECTION
	case 0x0710: { // PLANE_FOLLOW_ENTITY
		const int n=op==0x04D2 ? 6 : 4;
		collectParams(t,n);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		for (int i=op==0x0710 ? 3 : 1;i<n;++i) if (!isfinite(m_params[i].f)) return 0;
		PlaneOrder g{};
		if (op==0x0710) {
			g.mode=PlaneOrder::Follow;
			g.actor=m_params[1].i;
			g.car=m_params[2].i;
			g.low=fmaxf(0,m_params[3].f);
		} else {
			g.mode=op==0x04D2 ? PlaneOrder::Point : PlaneOrder::Heading;
			g.x=m_params[1].f;
			if (op==0x04D2) { g.y=m_params[2].f; g.z=m_params[3].f; }
			g.low=m_params[n-2].f;
			g.high=m_params[n-1].f;
		}
		m_host->planeOrder(m_params[0].i,g);
		return 0;
	}
	case 0x0594: // SET_VEHICLE_TO_FADE_IN
	case 0x0742: // SET_PLANE_THROTTLE
	case 0x08A4: { // CONTROL_MOVABLE_VEHICLE_PART
		collectParams(t,2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		const int h=m_params[0].i;
		if (op==0x0594) {
			const int alpha=m_params[1].i;
			m_host->vehicleAlpha(h,alpha<0 ? 0 : alpha>255 ? 255 : alpha);
		} else if (isfinite(m_params[1].f)) {
			const float value=fminf(1,fmaxf(0,m_params[1].f));
			if (op==0x0742) m_host->planeThrottle(h,value);
			else {
				m_host->moveComponent(h,value);
				m_host->updateAttachments();
			}
		}
		return 0;
	}
	case 0x0745: // PLANE_STARTS_IN_AIR
	case 0x091F: // GET_PLANE_UNDERCARRIAGE_POSITION
	case 0x0988: // GET_CURRENT_VEHICLE_PAINTJOB
	case 0x098D: { // GET_CAR_MOVING_COMPONENT_OFFSET
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (op==0x0745) { if (m_host) m_host->planeStart(h); }
		else if (op==0x0988) storeGlobalOrLocalInt(m_host ? m_host->currentPaint(h) : -1);
		else if (op==0x091F) storeGlobalOrLocalFloat(m_host ? m_host->gearPosition(h) : 0);
		else storeGlobalOrLocalFloat(m_host ? m_host->componentOffset(h) : 0);
		return 0;
	}
	case 0x070E: // PLANE_ATTACK_PLAYER
	case 0x0724: // HELI_ATTACK_PLAYER
	case 0x08A2: // PLANE_ATTACK_PLAYER_USING_DOG_FIGHT
		collectParams(t,3);
		if (t.faulted) return 2;
		if (m_host && !m_params[1].i && isfinite(m_params[2].f))
			m_host->attackPlayer(m_params[0].i,op,fmaxf(0,m_params[2].f));
		return 0;
	case 0x04A2: // HELI_GOTO_COORDS
	case 0x0727: // POLICE_HELI_CHASE_ENTITY
	case 0x0726: // HELI_FOLLOW_ENTITY
		collectParams(t,op == 0x04A2 ? 6 : 4);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		if (op == 0x04A2) m_host->heliGoto(m_params[0].i,m_params[1].f,m_params[2].f,
			m_params[3].f,m_params[4].f,m_params[5].f);
		else if (op==0x0727) m_host->heliChase(m_params[0].i,m_params[1].i,m_params[2].i,m_params[3].f);
		else m_host->heliFollow(m_params[0].i,m_params[1].i,m_params[2].i,m_params[3].f);
		return 0;
	case 0x0674: { // CUSTOM_PLATE_FOR_NEXT_CAR
		// Keep the DS operand-only path. The shared desktop and console
		// renderer consumes a pending plate when its model is spawned.
		// A second request for a different model does not replace it.
		// Labels can be fixed-width, length-prefixed or script variables.
		return customPlate(t,false);

	}
	case 0x06D9: // DELETE_MISSION_TRAINS
	case 0x06DA: // MARK_MISSION_TRAINS_AS_NO_LONGER_NEEDED
		if (m_host) m_host->finishTrains(0,op==0x06D9);
		return 0;
	case 0x07BD: // DELETE_MISSION_TRAIN
	case 0x07BE: // MARK_MISSION_TRAIN_AS_NO_LONGER_NEEDED
	case 0x06DE: // GET_TRAIN_CABOOSE
	case 0x0981: // HAS_TRAIN_DERAILED
	case 0x09E3: // FIND_TRAIN_DIRECTION
	case 0x0A06: // IS_NEXT_STATION_ALLOWED
	case 0x0A07: // SKIP_TO_NEXT_ALLOWED_STATION
	case 0x02D4: { // BOAT_STOP
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		switch (op) {
		case 0x07BD: case 0x07BE:
			if (m_host && h>0) m_host->finishTrains(h,op==0x07BD);
			break;
		case 0x06DE: storeGlobalOrLocalInt(m_host ? m_host->caboose(h) : -1); break;
		case 0x0981: updateCompareFlag(t,m_host && m_host->trainDerailed(h)); break;
		case 0x09E3: updateCompareFlag(t,m_host && m_host->trainClockwise(h)); break;
		case 0x0A06: updateCompareFlag(t,m_host && m_host->trainStation(h,false)); break;
		case 0x0A07: if (m_host) m_host->trainStation(h,true); break;
		case 0x02D4: if (m_host) m_host->boatStop(h); break;
		}
		return 0;
	}
	case 0x0A45: // SET_RAILTRACK_RESISTANCE_MULT
		collectParams(t,1);
		if (t.faulted) return 2;
		if (isfinite(m_params[0].f) && m_params[0].f>=0) m_rules.railResistance=m_params[0].f;
		return 0;
	case 0x02D3: // BOAT_GOTO_COORDS
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f) && isfinite(m_params[2].f) && isfinite(m_params[3].f))
			m_host->boatGoto(m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f);
		return 0;
	case 0x02DB: // SET_BOAT_CRUISE_SPEED
	case 0x0323: // ANCHOR_BOAT
	case 0x09CF: // SET_TRAIN_FORCED_TO_SLOW_DOWN
		collectParams(t,2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		if (op==0x09CF) m_host->trainStops(m_params[0].i,m_params[1].i!=0);
		else if (op==0x0323) m_host->boatAnchor(m_params[0].i,m_params[1].i!=0);
		else if (isfinite(m_params[1].f)) m_host->boatCruise(m_params[0].i,m_params[1].f);
		return 0;
	case 0x06D8: // CREATE_MISSION_TRAIN
		collectParams(t,5);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->createTrain(m_params[0].i,m_params[1].f,
			m_params[2].f,m_params[3].f,m_params[4].i != 0) : 0);
		return 0;
	case 0x07C7: // SET_MISSION_TRAIN_COORDINATES
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f) && isfinite(m_params[2].f) && isfinite(m_params[3].f))
			m_host->setTrainPos(m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f);
		return 0;
	case 0x06DC: // SET_TRAIN_SPEED
	case 0x06DD: // SET_TRAIN_CRUISE_SPEED
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f)) m_host->trainSpeed(m_params[0].i,m_params[1].f,op == 0x06DD);
		return 0;
	case 0x0995: // UNMARK_ALL_ROAD_NODES_AS_DONT_WANDER
		wanderMarks={};
		return 0;
	case 0x02C0: // GET_CLOSEST_CHAR_NODE
	case 0x0994: { // MARK_ROAD_NODE_AS_DONT_WANDER
		collectParams(t,3);
		if (t.faulted) return 2;
		float x=m_params[0].f, y=m_params[1].f, z=m_params[2].f;
		if (op == 0x0994) wanderMarks.add(x,y,z);
		else {
			const bool found = m_host && m_host->nearestPedNode(x,y,z);
			updateCompareFlag(t,found);
			if (found) {
				m_params[0].f=x; m_params[1].f=y; m_params[2].f=z;
			}
			storeParams(t,3);
		}
		return 0;
	}
	case 0x0915: // SET_WEATHER_TO_APPROPRIATE_TYPE_NOW
		if (m_host) m_host->appropriateWeather();
		return 0;
	case 0x0434: // START_CREDITS
		m_rules.presentation.credits={0,true};
		return 0;
	case 0x0435: // STOP_CREDITS
		m_rules.presentation.credits={};
		return 0;
	case 0x0436: // ARE_CREDITS_FINISHED
		updateCompareFlag(t,!m_rules.presentation.credits.running);
		return 0;
	case 0x04F9: // SET_EXTRA_COLOURS
	case 0x04FA: // CLEAR_EXTRA_COLOURS
		collectParams(t,op==0x04F9 ? 2 : 1);
		if (t.faulted) return 2;
		if (op==0x04F9) m_rules.presentation.extraColour.set(m_params[0].i,m_params[1].i!=0);
		else m_rules.presentation.extraColour.clear(m_params[0].i!=0);
		return 0;
	case 0x0971: // SYNC_WATER: CWaterLevel and the DS renderer already use flat water.
		return 0;
	case 0x09D7: // FORCE_INTERIOR_LIGHTING_FOR_PLAYER
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].i==0 || m_params[0].i==1) m_rules.presentation.interiorLight=m_params[1].i!=0;
		return 0;
	case 0x015D: // SET_TIME_SCALE
	case 0x032A: // SET_CAMERA_ZOOM
	case 0x043C: // SET_MUSIC_DOES_FADE
	case 0x08B1: case 0x08B2: // night / infrared vision
	case 0x08FD: // SET_HEATHAZE_EFFECT
	case 0x09EC: { // ALLOW_FIXED_CAMERA_COLLISION
		collectParams(t,1);
		if (t.faulted) return 2;
		auto& fx=m_rules.presentation;
		const int n=m_params[0].i;
		if (op==0x015D) {
			const float speed=m_params[0].f;
			if (isfinite(speed)) fx.scale=uint16_t(fmaxf(.0625f,fminf(2,speed))*256+.5f);
		} else if (op==0x032A) fx.zoom=unsigned(n)<=3 ? n : -1;
		else if (op==0x043C) fx.fadeMusic=n!=0;
		else if (op==0x08FD) fx.haze=n!=0;
		else if (op==0x09EC) fx.fixedCollision=n!=0;
		else {
			const auto mode=op==0x08B1 ? Presentation::Night : Presentation::Infrared;
			if (n) fx.vision=mode;
			else if (fx.vision==mode) fx.vision=Presentation::Normal;
		}
		return 0;
	}
	case 0x099D: // IS_NIGHT_VISION_ACTIVE
		updateCompareFlag(t,m_rules.presentation.vision==Presentation::Night);
		return 0;
	case 0x0A39: // GET_PLAYER_IN_CAR_CAMERA_MODE
		storeGlobalOrLocalInt(m_rules.carCamera<0 ? 2 : m_rules.carCamera);
		return 0;
	case 0x09F0: // RESET_VEHICLE_CAMERA_TWEAK
		m_rules.presentation.tweak={};
		return 0;
	case 0x09EF: { // SET_VEHICLE_CAMERA_TWEAK
		collectParams(t,4);
		if (t.faulted) return 2;
		for (int i=1; i<4; ++i) if (!isfinite(m_params[i].f)) return 0;
		if (m_params[0].i>=400 && m_params[0].i<=611)
			m_rules.presentation.tweak={m_params[0].i,fmaxf(.5f,fminf(40,m_params[1].f)),
				fmaxf(-10,fminf(10,m_params[2].f)),fmaxf(-45,fminf(60,m_params[3].f))*DEG_TO_RAD};
		return 0;
	}
	case 0x03FD: { // SET_DRUNK_INPUT_DELAY
		collectParams(t,2);
		if (t.faulted) return 2;
		// The first argument selects the pad, not a character handle.
		if (m_params[0].i==0)
			m_rules.presentation.steering.set(m_params[1].i);
		return 0;
	}
	case 0x052C: { // SET_PLAYER_DRUNKENNESS
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].u<=1)
			m_rules.presentation.drunk=drunkenness(m_params[1].i);
		return 0;
	}
	case 0x0834: case 0x099C: { // DO_CAMERA_BUMP / CAMERA_SET_SHAKE_SIMULATION_SIMPLE
		collectParams(t,op==0x0834 ? 2 : 3);
		if (t.faulted) return 2;
		auto& fx=m_rules.presentation;
		if (op==0x0834) {
			if (!isfinite(m_params[0].f) || !isfinite(m_params[1].f)) return 0;
			fx.bumpX=fmaxf(-.35f,fminf(.35f,m_params[0].f));
			fx.bumpY=fmaxf(-.35f,fminf(.35f,m_params[1].f));
			fx.bumpMs=280;
		} else {
			if (!isfinite(m_params[1].f) || !isfinite(m_params[2].f)) return 0;
			fx.pattern=m_params[0].u&3;
			fx.duration=fx.shakeMs=uint32_t(fmaxf(0,fminf(2147483648.f,m_params[1].f)));
			fx.amplitude=fmaxf(0,fminf(8,m_params[2].f));
		}
		return 0;
	}
	case 0x041D: // SET_NEAR_CLIP
	case 0x0924: // SET_DARKNESS_EFFECT
	case 0x0A2F: // SET_PHOTO_CAMERA_EFFECT
	case 0x09AD: { // SET_PLAYER_IN_CAR_CAMERA_MODE
		collectParams(t,op == 0x0924 ? 2 : 1);
		if (t.faulted) return 2;
		const int n=m_params[0].i;
		if (op == 0x041D) {
			const float d=m_params[0].f;
			m_rules.nearClip = d >= .05f && d <= 10.f ? d : .1f;
		} else if (op == 0x0924) m_rules.darkness = n ? (m_params[1].i > 0 ? 31 : 22) : 0;
		else if (op == 0x0A2F) m_rules.photoView = n != 0;
		else m_rules.carCamera = (unsigned)n <= 3 ? n : -1;
		return 0;
	}
	case 0x06D7: // SWITCH_RANDOM_TRAINS
		collectParams(t, 1);
		if (!t.faulted) setRandomTrains(m_params[0].i != 0);
		return 0;
	case 0x01EB: // SET_CAR_DENSITY_MULTIPLIER
	case 0x03DE: // SET_PED_DENSITY_MULTIPLIER
	case 0x03C7: { // SET_WANTED_MULTIPLIER
		collectParams(t, 1);
		if (t.faulted) return 2;
		const float f = m_params[0].f;
		const float scale = !(f > 0) ? 0 : f > 10 ? 10 : f;
		if (op == 0x01EB) m_rules.setCarDensity(scale);
		else if (op == 0x03DE) m_rules.pedDensity = scale;
		else m_rules.wanted = scale;
		return 0;
	}
	case 0x03F4: // SET_ALL_CARS_CAN_BE_DAMAGED
		collectParams(t, 1);
		if (!t.faulted) m_rules.carsCanBeDamaged = m_params[0].i != 0;
		return 0;
	case 0x04D8: // SET_CHAR_DROWNS_IN_WATER
	case 0x039C: // SET_CAR_WATERTIGHT
	case 0x03AB: // SET_CAR_STRONG
	case 0x0526: // SET_CHAR_STAY_IN_CAR_WHEN_JACKED
	case 0x09F6: // SET_CHAR_GET_OUT_UPSIDE_DOWN_CAR
	case 0x03ED: // SET_UPSIDEDOWN_CAR_NOT_DAMAGED
	case 0x02AB: // SET_CHAR_PROOFS
	case 0x02AC: // SET_CAR_PROOFS
	case 0x02A9: // SET_CHAR_ONLY_DAMAGED_BY_PLAYER
	case 0x02AA: // SET_CAR_ONLY_DAMAGED_BY_PLAYER
	case 0x03F5: // SET_CAR_CAN_BE_DAMAGED
	case 0x0957: // VEHICLE_DOES_PROVIDE_COVER
	case 0x09C4: // SET_PETROL_TANK_WEAKPOINT
	case 0x053F: // SET_CAN_BURST_CAR_TYRES
	case 0x0446: // SET_CHAR_SUFFERS_CRITICAL_HITS
	case 0x0568: // SET_CHAR_NEVER_TARGETTED
	case 0x039E: { // SET_CHAR_CANT_BE_DRAGGED_OUT
		using R = EntityRules;
		const bool proofs = op == 0x02AB || op == 0x02AC;
		const bool car = op == 0x039C || op == 0x03AB || op == 0x03ED ||
		                  op == 0x02AC || op == 0x02AA || op == 0x03F5 || op == 0x053F || op == 0x0957 || op == 0x09C4;
		collectParams(t, proofs ? 6 : 2);
		if (t.faulted) return 2;
		uint16_t mask = R::Proofs, bits = 0;
		if (proofs) {
			for (int i = 0; i < 5; ++i)
				if (m_params[i + 1].i) bits |= 1u << i;
		} else {
			bool enabled = m_params[1].i != 0;
			switch (op) {
			case 0x04D8: mask = R::NoDrown; enabled = !enabled; break;
			case 0x039C: mask = R::Watertight; break;
			case 0x03AB: mask = R::Strong; break;
			case 0x03ED: mask = R::NoRolloverDamage; break;
			case 0x0526: mask = R::StayWhenJacked; break;
			case 0x09F6: mask = R::StayOverturned; enabled = !enabled; break;
			case 0x03F5: mask = R::Invulnerable; enabled = !enabled; break;
			case 0x0957: mask = R::ProvidesCover; break;
			case 0x09C4: mask = R::PetrolWeakpoint; break;
			case 0x053F: mask = R::ProtectTyres; enabled = !enabled; break;
			case 0x0446: mask = R::NoCritical; enabled = !enabled; break;
			case 0x0568: mask = R::NoTarget; break;
			case 0x039E: mask = R::NoDrag; break;
			default: mask = R::OnlyPlayer; break;
			}
			if (enabled) bits = mask;
		}
		const int handle = m_params[0].i;
		if (!car && handle == 1) m_rules.player.set(mask, bits);
		else if (m_host && car) m_host->setCarRules(handle, mask, bits);
		else if (m_host) m_host->setCharRules(handle, mask, bits);
		return 0;
	}
	case 0x0223: // SET_CHAR_HEALTH char hp
		collectParams(t, 2);
		if (m_host) m_host->setCharHealth(m_params[0].i, m_params[1].i);
		return 0;
	case 0x0226: // GET_CHAR_HEALTH char -> hp
		collectParams(t, 1);
		storeGlobalOrLocalInt(m_host ? m_host->getCharHealth(m_params[0].i) : 100);
		return 0;
	case 0x0117: // IS_PLAYER_DEAD
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->isPlayerDead());
		return 0;
	case 0x0184: case 0x0185: { // IS_CHAR_HEALTH_GREATER / IS_CAR_HEALTH_GREATER
		collectParams(t, 2);
		const int h = m_params[0].i, hp = m_params[1].i;
		updateCompareFlag(t, m_host && (op == 0x0184 ?
		    m_host->doesCharExist(h) && m_host->getCharHealth(h) > hp :
		    m_host->doesCarExist(h) && m_host->getCarHealth(h) > hp));
		return 0;
	}
	case 0x0118: // IS_CHAR_DEAD char
		collectParams(t, 1);
		updateCompareFlag(t, !m_host || m_host->isCharDead(m_params[0].i));
		return 0;
	case 0x056D: // DOES_CHAR_EXIST char
		collectParams(t, 1);
		updateCompareFlag(t, m_host && (m_params[0].i!=1 || !m_rules.playerRemoved) && m_host->doesCharExist(m_params[0].i));
		return 0;
#ifndef ARM9
	case 0x0B39: // SAMP_GET_SERVER_ADDRESS
	case 0x0B3A: { // SAMP_GET_SERVER_NAME
		int port=0;
		const char* value=m_host ? m_host->serverInfo(op==0x0B3A,port) : "";
		Param* dst=varPtr(t,16);
		if (t.faulted) return 2;
		if (dst) {
			memset(dst,0,16);
			const size_t n=strlen(value);
			memcpy(dst,value,n<16 ? n : 16);
		}
		if (op==0x0B39) storeGlobalOrLocalInt(port);
		return 0;
	}
	case 0x0B2A: // SAMP_GET_PLAYER_PING
	case 0x0B65: // SAMP_GET_PLAYER_SCORE
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->networkStat(m_params[0].i,op==0x0B2A) : 0);
		return 0;
	case 0x0AF9: { // SAMP_SEND_CHAT_MESSAGE, terminated by PARAM_END
		char format[130],line[129]={};
		readTextLabel(t,format,sizeof format);
		unsigned used=0;
		bool ok=!t.faulted;
		for (const char* p=format;ok && *p;++p) {
			if (used==128) { ok=false; break; }
			if (*p!='%') { line[used++]=*p; continue; }
			if (*++p=='%') { line[used++]='%'; continue; }
			// Construct a bounded, typed conversion. Never use a script as
			// a printf format or dereference a number as a string pointer.
			char spec[12]={'%'};
			int len=1;
			if (*p=='-' || *p=='+') spec[len++]=*p++;
			for (int i=0;i<3 && *p>='0' && *p<='9';i++) spec[len++]=*p++;
			if (*p=='.') {
				spec[len++]=*p++;
				if (*p>='0' && *p<='9') spec[len++]=*p++;
			}
			uint8_t type=0;
			if (!*p || !strchr("sdiufxXc",*p) || !readBytes(t.ip,&type,1,t.codeSlot()) || !type) {
				ok=false;
				break;
			}
			spec[len]=*p;
			int n=0;
			if (*p=='s') {
				char text[130];
				readTextLabel(t,text,sizeof text);
				n=snprintf(line+used,sizeof line-used,spec,text);
			} else {
				collectParams(t,1);
				if (t.faulted) return 2;
				const auto& value=m_params[0];
				if (*p=='f') n=snprintf(line+used,sizeof line-used,spec,double(value.f));
				else if (strchr("uxX",*p)) n=snprintf(line+used,sizeof line-used,spec,unsigned(value.u));
				else n=snprintf(line+used,sizeof line-used,spec,int(value.i));
			}
			if (n<0 || unsigned(n)>128-used) ok=false;
			else used+=unsigned(n);
		}
		// Even rejected messages must leave the next opcode aligned.
		for (;;) {
			uint8_t type=0;
			if (t.faulted || !readBytes(t.ip,&type,1,t.codeSlot())) { t.faulted=true; return 2; }
			if (type==PARAM_END) { ++t.ip; break; }
			ok=false;
			if (!skipOneParam(t,false)) { t.faulted=true; return 2; }
		}
		if (ok && used && !memchr(line,0,used) && m_host) m_host->networkChat(line);
		return 0;
	}
	case 0x0AFD: // SAMP_SET_SPECIAL_ACTION
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->setNetworkAction(m_params[0].u);
		return 0;
	case 0x0B62: { // SAMP_GET_PLAYER_SPECIAL_ACTION
		collectParams(t,1);
		if (t.faulted) return 2;
		const int action=m_host ? m_host->networkAction(m_params[0].u) : -1;
		storeGlobalOrLocalInt(action<0 ? 0 : action);
		updateCompareFlag(t,action>=0);
		return 0;
	}
	case 0x0AFC: // SAMP_SEND_SCM_EVENT (network car ID, type, arg1, arg2)
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_host) m_host->networkTuning(m_params);
		return 0;
	case 0x0BCA: // SAMP_SEND_CLICK_TEXTDRAW
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->clickTextDraw(m_params[0].u & 65535);
		return 0;
	case 0x0BCD: // SAMP_SEND_EDIT_OBJECT
	case 0x0BCE: // SAMP_SEND_EDIT_ATTACHED_OBJECT
		collectParams(t,op==0x0BCD ? 9 : 13);
		if (t.faulted) return 2;
		if (m_host) m_host->networkEdit(op==0x0BCE,m_params);
		return 0;
	case 0x0BD5: // SAMP_IS_SCOREBOARD_VISIBLE
		updateCompareFlag(t,m_host && m_host->scoreboardVisible());
		return 0;
	case 0x0BD6: // SAMP_SET_SCOREBOARD_VISIBILITY
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->showScoreboard(m_params[0].i!=0);
		return 0;
#endif
	case 0x0109: // ADD_SCORE player delta
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host) m_host->addMoney(m_params[1].i);
		return 0;
	case 0x010A: // IS_SCORE_GREATER
		collectParams(t,2);
		if (t.faulted) return 2;
		updateCompareFlag(t,m_host && (unsigned)m_params[0].i<=1 && m_host->getMoney()>m_params[1].i);
		return 0;
	case 0x04FC: // GET_WHEELIE_STATS
	case 0x07F1: // IS_PLAYER_PERFORMING_WHEELIE
	case 0x07F2: { // IS_PLAYER_PERFORMING_STOPPIE
		collectParams(t,1);
		if (t.faulted) return 2;
		const bool valid=(unsigned)m_params[0].i<=1;
		if (op==0x04FC) {
			for (int i=0;i<3;++i) {
				m_params[2*i].i=valid ? stunts.last[i].ms : 0;
				m_params[2*i+1].f=valid ? stunts.last[i].distance : 0;
			}
			storeParams(t,6);
		} else updateCompareFlag(t,valid && stunts.active==(op==0x07F1 ? StuntStats::Wheelie : StuntStats::Stoppie));
		return 0;
	}
	case 0x010B: // STORE_SCORE player -> money
		collectParams(t, 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->getMoney() : 0);
		return 0;
	case 0x010D: // ALTER_WANTED_LEVEL player level
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host) m_host->setWanted(m_params[1].i, false);
		return 0;
	case 0x010E: // ALTER_WANTED_LEVEL_NO_DROP player level
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host) m_host->setWanted(m_params[1].i, true);
		return 0;
	case 0x09D4: // CLEAR_WANTED_LEVEL_IN_GARAGE
		if (m_host) m_host->suspendWanted();
		return 0;
	case 0x0110: // CLEAR_WANTED_LEVEL player
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_host) m_host->setWanted(0, false);
		return 0;
	case 0x01F0: { // SET_MAX_WANTED_LEVEL
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int n = m_params[0].i;
		m_rules.maxWanted = n < 0 ? 0 : n > 6 ? 6 : n;
		if (m_host && (m_host->wantedLevel() > m_rules.maxWanted || !m_rules.maxWanted))
			m_host->setWanted(m_rules.maxWanted, false);
		return 0;
	}
	case 0x050F: // GET_MAX_WANTED_LEVEL
		storeGlobalOrLocalInt(m_rules.maxWanted);
		return 0;
	case 0x01C0: // STORE_WANTED_LEVEL
		collectParams(t, 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->wantedLevel() : 0);
		return 0;
	case 0x010F: // IS_WANTED_LEVEL_GREATER
		collectParams(t, 2);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->wantedLevel() > m_params[1].i);
		return 0;
	case 0x0741: // HAS_CHAR_BEEN_ARRESTED
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->arrested(m_params[0].i));
		return 0;
	case 0x01F7: // SET_POLICE_IGNORE_PLAYER
	case 0x03BF: // SET_EVERYONE_IGNORE_PLAYER
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (op == 0x01F7) m_rules.policeIgnore = m_params[1].i != 0;
		else m_rules.everyoneIgnore = m_params[1].i != 0;
		return 0;
	case 0x099E: // SET_CREATE_RANDOM_COPS
		collectParams(t, 1);
		if (t.faulted) return 2;
		m_rules.randomCops = m_params[0].i != 0;
		return 0;
	case 0x09C3: { // IS_COP_VEHICLE_IN_AREA_3D_NO_SAVE
		collectParams(t, 6);
		if (t.faulted) return 2;
		float lo[3], hi[3];
		for (int i = 0; i < 3; ++i) {
			const float a = m_params[i].f, b = m_params[i+3].f;
			lo[i] = a < b ? a : b;
			hi[i] = a < b ? b : a;
		}
		updateCompareFlag(t, m_host && m_host->policeVehicleInBox(lo, hi));
		return 0;
	}
	case 0x0781: // GET_WEAPONTYPE_MODEL
	case 0x0782: // GET_WEAPONTYPE_SLOT
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(op==0x0781 ? Inventory::model(m_params[0].i) : Inventory::slot(m_params[0].i));
		return 0;
	case 0x04B8: { // GET_CHAR_WEAPON_IN_SLOT
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,slot=m_params[1].i;
		const int type=m_host && unsigned(slot)<Inventory::Slots && m_host->doesCharExist(h) ?
		               m_host->weaponInSlot(h,slot) : 0;
		m_params[0].i=type;
		m_params[1].i=type ? m_host->getCharWeaponAmmo(h,type) : 0;
		m_params[2].i=Inventory::model(type);
		storeParams(t,3);
		return 0;
	}
	case 0x0114: // ADD_AMMO_TO_CHAR
	case 0x017B: { // SET_CHAR_AMMO
		collectParams(t,3);
		if (t.faulted) return 2;
		const int h=m_params[0].i,type=m_params[1].i;
		if (m_host && Inventory::supported(type) && m_host->doesCharExist(h) && m_host->hasItem(h,type)) {
			const int old=op==0x0114 ? m_host->getCharWeaponAmmo(h,type) : 0;
			m_host->setCharAmmo(h,type,Inventory::amount(old,m_params[2].i));
		}
		return 0;
	}
	case 0x048F: // REMOVE_ALL_CHAR_WEAPONS
	case 0x0555: { // REMOVE_WEAPON_FROM_CHAR
		collectParams(t,op==0x048F ? 1 : 2);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (m_host && m_host->doesCharExist(h) && (op==0x048F || Inventory::supported(m_params[1].i)))
			m_host->removeCharWeapon(h,op==0x048F ? -1 : m_params[1].i);
		return 0;
	}
	case 0x0331: // SET_PLAYER_FAST_RELOAD
	case 0x0563: { // ENSURE_PLAYER_HAS_DRIVE_BY_WEAPON
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].i || m_rules.playerRemoved) return 0;
		if (op==0x0331) m_rules.playerCombat.fastReload=m_params[1].i!=0;
		else if (m_host) {
			const int type=m_host->weaponInSlot(1,4), count=Inventory::amount(0,m_params[1].i);
			if (type) m_host->setCharAmmo(1,type,count);
			else if (count) m_host->giveCharWeapon(1,28,count);
		}
		return 0;
	}
	case 0x01B2: // GIVE_WEAPON_TO_CHAR char wep ammo
		collectParams(t, 3);
		if (t.faulted) return 2;
		if (m_host) m_host->giveCharWeapon(m_params[0].i, m_params[1].i, m_params[2].i);
		return 0;
	case 0x01B9: // SET_CURRENT_CHAR_WEAPON char wep
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host) m_host->setCharWeapon(m_params[0].i, m_params[1].i);
		return 0;
	case 0x0491: // HAS_CHAR_GOT_WEAPON
	case 0x02D8: // IS_CURRENT_CHAR_WEAPON
		collectParams(t,2);
		updateCompareFlag(t,!t.faulted && m_host && m_host->doesCharExist(m_params[0].i) &&
		                  (op == 0x0491 ? m_host->hasItem(m_params[0].i,m_params[1].i)
		                                : m_host->getCharWeapon(m_params[0].i) == m_params[1].i));
		return 0;
	case 0x0835: // GET_CURRENT_DATE
	case 0x07D0: { // GET_CURRENT_DAY_OF_WEEK
		ClockSnapshot clock{};
		if (m_host) m_host->readClock(clock);
		if (op==0x0835) {
			m_params[0].i=clock.day;
			m_params[1].i=clock.month;
			storeParams(t,2);
		} else storeGlobalOrLocalInt(clock.weekday);
		return 0;
	}
	case 0x040C: // IS_GERMAN_GAME
		updateCompareFlag(t,m_host && m_host->language()==2);
		return 0;
	case 0x0485: // IS_PC_VERSION
#if (defined(__linux__) && !defined(__ANDROID__)) || defined(__OpenBSD__) || defined(_WIN32) || defined(__APPLE__) || defined(__FreeBSD__)
		updateCompareFlag(t,true);
		return 0;
#else
		[[fallthrough]];
#endif
	case 0x0A49: // IS_XBOX_VERSION
	case 0x059A: // IS_AUSTRALIAN_GAME
	case 0x0A4D: // IS_JAPANESE_VERSION
		// No Xbox or region-specific builds.
		updateCompareFlag(t,false);
		return 0;
	case 0x0867: // IS_PROCEDURAL_INTERIOR_ACTIVE
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,m_host && m_params[0].i>0 && m_host->objectArea()==m_params[0].i);
		return 0;
	case 0x059D: // SHUFFLE_CARD_DECKS
		collectParams(t,1);
		if (t.faulted) return 2;
		m_decks=m_params[0].i<1 ? 1 : m_params[0].i>255 ? 255 : m_params[0].i;
		m_cardsLeft=0;
		return 0;
	case 0x059E: { // FETCH_NEXT_CARD
		if (!m_cardsLeft) {
			memset(m_cards,m_decks,sizeof m_cards);
			m_cardsLeft=52*m_decks;
		}
		// Select one of the remaining copies without modulo bias.
		const uint32_t limit=32768u-32768u%m_cardsLeft;
		uint32_t pick;
		do { pick=nextRand(); } while (pick>=limit);
		pick%=m_cardsLeft;
		int card=0;
		while (pick>=m_cards[card]) pick-=m_cards[card++];
		--m_cards[card];
		--m_cardsLeft;
		storeGlobalOrLocalInt(card+1);
		return 0;
	}
	case 0x09FB: // GET_CURRENT_LANGUAGE
	case 0x0A0F: { // HAS_LANGUAGE_CHANGED
		const int language = m_host ? m_host->language() : 0;
		if (op == 0x09FB) storeGlobalOrLocalInt(language);
		else updateCompareFlag(t, m_language != language);
		m_language = language;
		return 0;
	}
	case 0x07EF: // GET_CITY_FROM_COORDS
	case 0x0842: // GET_CITY_PLAYER_IS_IN
	case 0x08D3: { // GET_CURRENT_POPULATION_ZONE_TYPE
		float x = 0, y = 0, z = 0;
		if (op == 0x07EF) {
			collectParams(t,3);
			x = m_params[0].f; y = m_params[1].f; z = m_params[2].f;
		} else {
			if (op == 0x0842) collectParams(t,1);
			if (m_host) m_host->getPlayerPos(x,y,z);
		}
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(!m_host ? 0 : op == 0x08D3 ? m_host->populationZone(x,y) : m_host->cityAt(x,y,z));
		return 0;
	}
	case 0x0154: // IS_CHAR_IN_ZONE
	case 0x0583: { // IS_PLAYER_IN_INFO_ZONE
		collectParams(t,1);
		char label[9]{};
		if (!t.faulted) readTextLabel(t,label,sizeof label);
		if (t.faulted) return 2;
		const bool player = op == 0x0583;
		const int id = m_params[0].i;
		const int handle = player ? 1 : id;
		float x,y,z;
		updateCompareFlag(t, m_host && (!player || id == 0) && !(handle == 1 && m_rules.playerRemoved) &&
		                  m_host->getCharPos(handle,x,y,z) && m_host->inZone(label,x,y,z,player));
		return 0;
	}
	case 0x08CA: // INIT_ZONE_POPULATION_SETTINGS
	case 0x0A13: // MANAGE_ALL_POPULATION
		if (m_host) m_host->refreshPopulation(op == 0x08CA);
		return 0;
	case 0x0237: { // SET_GANG_WEAPONS
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_params[0].u>=10) return 0;
		auto& gear=m_rules.gangGear[m_params[0].i];
		for (int i=0;i<3;++i) gear.types[i]=Inventory::supported(m_params[i+1].i) ? m_params[i+1].i : 0;
		gear.custom=true;
		return 0;
	}
	case 0x098A: // SET_GUNSHOT_SENSE_RANGE_FOR_RIOT2
		collectParams(t,1);
		if (t.faulted) return 2;
		if (isfinite(m_params[0].f)) m_rules.riotHearing=fmaxf(0,m_params[0].f);
		return 0;
	case 0x0A3D: // ACTIVATE_PIMP_CHEAT
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.pimpCheat=m_params[0].i!=0;
		return 0;
	case 0x0A43: // GET_RID_OF_PLAYER_PROSTITUTE
		if (m_host) m_host->dismissCompanions();
		return 0;
	case 0x06C8: // SET_LA_RIOTS
	case 0x06CF: // DISPLAY_TIMER_BARS
		collectParams(t,1);
		if (t.faulted) return 2;
		if (op == 0x06C8) m_rules.riots = m_params[0].i != 0;
		else m_hud.timerBars = m_params[0].i != 0;
		return 0;
	case 0x03B7: // SWITCH_WORLD_PROCESSING
		collectParams(t,1);
		if (!t.faulted) m_rules.processWorld=m_params[0].i!=0;
		return t.faulted ? 2 : 0;
	case 0x0A19: { // SET_AREA_NAME
		char key[9]{};
		readTextLabel(t,key,sizeof key);
		if (t.faulted) return 2;
		memcpy(m_visibility.areaKey,key,sizeof key);
		m_visibility.areaMs=*key ? 5000 : 0;
		return 0;
	}
	case 0x07DF: { // REMOVE_OIL_PUDDLES_IN_AREA
		collectParams(t,4);
		if (t.faulted) return 2;
		const float x=m_params[0].f,y=m_params[1].f,u=m_params[2].f,v=m_params[3].f;
		if (!isfinite(x) || !isfinite(y) || !isfinite(u) || !isfinite(v)) return 0;
		for (auto& s:effects.slots)
			if (s.kind==WorldEffects::Oil && (!m_host || s.area==13 || s.area==m_host->objectArea()) &&
			    s.x>=fminf(x,u) && s.x<=fmaxf(x,u) && s.y>=fminf(y,v) && s.y<=fmaxf(y,v)) s={};
		return 0;
	}
	case 0x0339: { // IS_AREA_OCCUPIED
		collectParams(t,11);
		if (t.faulted) return 2;
		AreaBox box{};
		int mask=0;
		for (int i=0;i<3;++i) {
			const float a=m_params[i].f,b=m_params[i+3].f;
			if (!isfinite(a) || !isfinite(b)) { updateCompareFlag(t,false); return 0; }
			box.lo[i]=fminf(a,b);
			box.hi[i]=fmaxf(a,b);
		}
		for (int i=0;i<5;++i) if (m_params[i+6].i) mask|=1<<i;
		bool hit=m_host && mask && m_host->areaOccupied(box,mask);
		if (!hit && (mask&Sight::Particles)) {
			const int area=m_host ? m_host->objectArea() : 0;
			for (const auto& s:effects.slots)
				if ((s.playing || s.remaining) && (s.area==13 || s.area==area) && box.overlaps(s.x,s.y,s.z)) hit=true;
			for (const auto& p:effects.puffs)
				if (p.life && p.area==area && box.overlaps(p.sprite.x,p.sprite.y,p.sprite.z)) hit=true;
		}
		updateCompareFlag(t,hit);
		return 0;
	}
	case 0x0985: { // SET_CHAR_USES_COLLISION_CLOSEST_OBJECT_OF_TYPE
		collectParams(t,7);
		if (t.faulted) return 2;
		if (!m_host || !(m_params[3].f>=0)) return 0;
		const int actor=m_params[6].i;
		auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
		auto& pool=m_host->objects;
		const auto* obj=pool.closest(m_params[4].i,m_params[0].f,m_params[1].f,m_params[2].f,
		                             m_params[3].f,m_host->objectArea());
		if (c && obj) {
			const int h=1+int(obj-pool.slots);
			if (!m_params[5].i) c->ignoredObject=h;
			else if (c->ignoredObject==h) c->ignoredObject=0;
		}
		return 0;
	}
	case 0x03B6: // SWAP_NEAREST_BUILDING_MODEL
	case 0x088D: // SET_USES_COLLISION_OF_CLOSEST_OBJECT_OF_TYPE
	case 0x0363: { // SET_VISIBILITY_OF_CLOSEST_OBJECT_OF_TYPE
		collectParams(t,6);
		if (t.faulted) return 2;
		if (m_host && m_params[3].f >= 0) {
			auto& pool = m_host->objects;
			const auto* obj = pool.closest(m_params[4].i,m_params[0].f,m_params[1].f,m_params[2].f,
			                               m_params[3].f,m_host->objectArea());
			const int value=m_params[5].i;
			if (op!=0x0363) {
				const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
				float r=m_params[3].f;
				if (obj && op==0x088D) {
					const float dx=x-obj->pos[0],dy=y-obj->pos[1],dz=z-obj->pos[2];
					r=sqrtf(dx*dx+dy*dy+dz*dz);
				}
				if (m_host->editBuilding(x,y,z,r,m_params[4].i,value,op==0x03B6) || op==0x03B6) return 0;
			}
			if (obj) {
				auto& o=pool.slots[obj-pool.slots];
				if (op==0x088D) m_host->setObjectCollision(int(&o-pool.slots)+1,value!=0);
				else o.visible=value!=0;
			}
		}
		return 0;
	}
	case 0x0827: { // CONNECT_LODS
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) m_host->objects.connectLods(m_params[0].i,m_params[1].i);
		return 0;
	}
	case 0x08E8: { // ATTACH_ANIMS_TO_MODEL
		collectParams(t,1);
		char block[17]{};
		if (!t.faulted) readTextLabel(t,block,sizeof block);
		if (!t.faulted && m_host) m_host->attachModelAnimation(m_params[0].i,block);
		return 0;
	}
	case 0x0500: // IS_PLAYER_WEARING
	case 0x087B: // GIVE_PLAYER_CLOTHES_OUTSIDE_SHOP
	case 0x0784: // GIVE_PLAYER_CLOTHES
	case 0x08F7: // GET_CLOTHES_ITEM
	case 0x0793: // STORE_CLOTHES_STATE
	case 0x0794: // RESTORE_CLOTHES_STATE
	case 0x070D: { // BUILD_PLAYER_MODEL
		initClothes();
		if (op == 0x0500) {
			collectParams(t,2);
			if (t.faulted) return 2;
			const unsigned player=m_params[0].u, part=m_params[1].u;
			char name[32]{};
			readTextLabel(t,name,sizeof name);
			if (t.faulted) return 2;
			updateCompareFlag(t,player<=1 && part<18 && m_clothes.parts[part].model == Clothes::key(name));
			return 0;
		}
		if (op == 0x0793) { m_savedClothes = m_clothes; m_storedClothes = true; return 0; }
		if (op == 0x0794) {
			if (!m_storedClothes) return 0;
			m_clothes = m_savedClothes;
		} else collectParams(t,op == 0x0784 ? 4 : op == 0x08F7 ? 2 : 1);
		if (t.faulted) return 2;
		if (op == 0x070D || op == 0x0794) {
			if (m_host) m_host->buildClothes(m_clothes);
			return 0;
		}
		if (op == 0x08F7) {
			const auto item = m_params[1].u < 18 ? m_clothes.parts[m_params[1].u] : Clothes::Item{};
			m_params[0].u = item.texture; m_params[1].u = item.model;
			storeParams(t,2);
			return 0;
		}
		if (op == 0x0784) {
			if (m_params[3].u < 18) m_clothes.parts[m_params[3].u] = {m_params[1].u,m_params[2].u};
		} else {
			char texture[33]{}, model[33]{};
			readTextLabel(t,texture,sizeof texture);
			if (!t.faulted) readTextLabel(t,model,sizeof model);
			if (t.faulted) return 2;
			collectParams(t,1);
			if (!t.faulted && m_params[0].u < 18)
				m_clothes.parts[m_params[0].u] = {Clothes::key(texture),Clothes::key(model)};
		}
		return 0;
	}
	case 0x0470: // GET_CURRENT_CHAR_WEAPON char -> wep
		collectParams(t, 1);
		storeGlobalOrLocalInt(m_host ? m_host->getCharWeapon(m_params[0].i) : 0);
		return 0;
	case 0x041A: // GET_AMMO_IN_CHAR_WEAPON char wep -> ammo
		collectParams(t, 2);
		storeGlobalOrLocalInt(m_host ? m_host->getCharWeaponAmmo(m_params[0].i, m_params[1].i) : 0);
		return 0;
	case 0x046C: // GET_DRIVER_OF_CAR
		collectParams(t, 1);
		storeGlobalOrLocalInt(m_host ? m_host->driverOf(m_params[0].i) : 0);
		return 0;
	case 0x089E: // GET_RANDOM_CHAR_IN_SPHERE_ONLY_DRUGS_BUYERS
	case 0x0A3E: { // GET_RANDOM_CHAR_IN_AREA_OFFSET_NO_SAVE
		const bool buyers=op==0x089E;
		collectParams(t,buyers ? 4 : 6);
		if (t.faulted) return 2;
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
		FireRegion bounds{x,y,z,m_params[3].f,0,0,true};
		if (!buyers) {
			const float a=m_params[3].f,b=m_params[4].f,c=m_params[5].f;
			bounds={x-a,y-b,z-c,x+a,y+b,z+c,false};
		}
		storeGlobalOrLocalInt(m_host ? m_host->firstPed(bounds,buyers) : 0);
		return t.faulted ? 2 : 0;
	}
	case 0x0376: // CREATE_RANDOM_CHAR
		collectParams(t,3);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->randomPed(m_params[0].f,m_params[1].f,m_params[2].f,nextRand()) : 0);
		return 0;
	case 0x0561: { // CREATE_RANDOM_CHAR_AS_PASSENGER
		collectParams(t,2);
		if (t.faulted) return 2;
		const int car = m_params[0].i, seat = m_params[1].i;
		int h = 0;
		float x,y,z;
		if (m_host && seat >= -1 && seat <= 2 && m_host->getCarPos(car,x,y,z)) {
			h = m_host->randomPed(x,y,z,nextRand());
			if (h) {
				m_host->warpPassenger(h,car,seat);
				if (m_host->passengerCar(h) != car && !m_host->passengerBusy(h)) {
					m_host->deleteChar(h);
					h = 0;
				}
			}
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x08E5: { // GET_RANDOM_CHAR_IN_SPHERE_NO_BRAIN
		collectParams(t,4);
		if (t.faulted) return 2;
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f,r=m_params[3].f;
		storeGlobalOrLocalInt(m_host && isfinite(x) && isfinite(y) && isfinite(z) && isfinite(r) && r>=0 ?
		                      m_host->nearestIdlePed(x,y,z,r) : 0);
		return 0;
	}
	case 0x02DD: // GET_RANDOM_CHAR_IN_ZONE
	case 0x073F: { // GET_RANDOM_CHAR_IN_SPHERE
		const bool zone = op == 0x02DD;
		char label[9]{};
		if (zone) readTextLabel(t,label,sizeof label);
		if (t.faulted) return 2;
		collectParams(t,zone ? 3 : 7);
		if (t.faulted) return 2;
		const auto* flags = m_params + (zone ? 0 : 4);
		const unsigned mask = (flags[0].i ? 1 : 0) | (flags[1].i ? 2 : 0) | (flags[2].i ? 4 : 0);
		int h = 0;
		if (m_host && mask && (zone ? label[0] != 0 : m_params[3].f >= 0))
			h = m_host->findPed(zone ? label : nullptr,zone ? 0 : m_params[0].f,zone ? 0 : m_params[1].f,
			                    zone ? 0 : m_params[2].f,zone ? 0 : m_params[3].f,mask,nextRand());
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x0560: // CREATE_RANDOM_CHAR_AS_DRIVER
	case 0x0129: { // CREATE_CHAR_INSIDE_CAR
		const bool random = op == 0x0560;
		collectParams(t, random ? 1 : 3);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->createDriver(m_params[0].i, random ? 4 : m_params[1].i,
		                                                   random ? -1 : m_params[2].i, random ? nextRand() : 0, random) : 0);
		return 0;
	}
	case 0x01E9: // GET_NUMBER_OF_PASSENGERS
	case 0x01EA: // GET_MAXIMUM_NUMBER_OF_PASSENGERS
	case 0x0811: { // GET_CAR_CHAR_IS_USING
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		storeGlobalOrLocalInt(!m_host ? 0 : op==0x0811 ? m_host->carUsing(h) :
		                      op==0x01E9 ? m_host->passengerCount(h) : m_host->passengerCapacity(h));
		return 0;
	}
	case 0x0431: // IS_CAR_PASSENGER_SEAT_FREE
	case 0x0432: { // GET_CHAR_IN_CAR_PASSENGER_SEAT
		collectParams(t,2);
		if (t.faulted) return 2;
		const int car=m_params[0].i, seat=m_params[1].i;
		if (op==0x0431) updateCompareFlag(t,m_host && m_host->seatFree(car,seat));
		else storeGlobalOrLocalInt(m_host ? m_host->seatOccupant(car,seat) : 0);
		return 0;
	}
	case 0x0430: // WARP_CHAR_INTO_CAR_AS_PASSENGER
		collectParams(t,3);
		if (t.faulted) return 2;
		if (m_host) {
			cancelRun(m_params[0].i);
			m_host->warpPassenger(m_params[0].i,m_params[1].i,m_params[2].i);
		}
		return 0;
	case 0x0362: { // WARP_CHAR_FROM_CAR_TO_COORD
		collectParams(t,4);
		if (t.faulted) return 2;
		const int actor=m_params[0].i;
		const float x=m_params[1].f, y=m_params[2].f, z=m_params[3].f;
		if (!m_host || !m_host->doesCharExist(actor) || !isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		cancelRun(actor);
		m_host->taskLeaveNow(actor,m_host->carUsing(actor));
		m_host->taskClear(actor);
		m_host->detachChar(actor);
		m_host->setCharPos(actor,x,y,z);
		return 0;
	}
	case 0x068B: // TASK_EVERYONE_LEAVE_CAR
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->everyoneLeave(m_params[0].i);
		return 0;
	case 0x01C8: { // CREATE_CHAR_AS_PASSENGER car pedType modelId seat -> handle
		collectParams(t, 4);
		float x = 0, y = 0, z = 0;
		if (t.faulted) return 2;
		const bool valid = m_host && m_host->getCarPos(m_params[0].i, x, y, z);
		const int h = valid ? m_host->createChar(m_params[1].i, m_params[2].i, x + 1.2f, y, z) : 0;
		// Creation has no timeout. The vehicle may still be streaming its seat layout.
		if (h) m_host->warpPassenger(h, m_params[0].i, m_params[3].i);
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x0888: // ADD_BLIP_FOR_DEAD_CHAR
	case 0x0187: { // ADD_BLIP_FOR_CHAR char -> blip
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int b = m_host ? m_host->addBlipForChar(m_params[0].i) : 0;
		if (op==0x0888 && b) {
			if (auto* r=m_host->scriptRadar()) r->display(b,3);
		}
		storeGlobalOrLocalInt(b);
		return 0;
	}
	case 0x0188: { // ADD_BLIP_FOR_OBJECT obj -> blip
		collectParams(t, 1);
		const int b = m_host ? m_host->addBlipForObject(m_params[0].i) : 0;
		storeGlobalOrLocalInt(b);
		return 0;
	}
	case 0x03A2: // SET_CAR_STATUS
	case 0x0477: // SET_CAR_TEMP_ACTION
	case 0x0704: // CAR_GOTO_COORDINATES_RACING
	case 0x07F8: // SET_CAR_FOLLOW_CAR
	case 0x0987: // GET_CAR_BLOCKING_CAR
	case 0x09C9: // REMOVE_CHAR_FROM_CAR_MAINTAIN_POSITION
	case 0x09CB: { // IS_CAR_TOUCHING_CAR
		const int count=op==0x0987 ? 1 : op==0x0704 ? 4 : op==0x0477 || op==0x07F8 ? 3 : 2;
		collectParams(t,count);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (op==0x0987) storeGlobalOrLocalInt(m_host ? m_host->blockingCar(h) : -1);
		else if (op==0x09CB) updateCompareFlag(t,m_host && h!=m_params[1].i && m_host->carsTouching(h,m_params[1].i));
		else if (m_host) {
			if (op==0x03A2) m_host->setCarStatus(h,m_params[1].i);
			else if (op==0x0477) m_host->tempDrive(0,h,m_params[1].i,m_params[2].i);
			else if (op==0x09C9) m_host->leaveAtSeat(h,m_params[1].i);
			else if (op==0x07F8) {
				const float gap=m_params[2].f;
				if (h!=m_params[1].i && isfinite(gap) && gap>=0) m_host->followCar(h,m_params[1].i,gap);
			} else if (isfinite(m_params[1].f) && isfinite(m_params[2].f) && isfinite(m_params[3].f))
				m_host->raceCar(h,m_params[1].f,m_params[2].f,m_params[3].f);
		}
		return 0;
	}
	case 0x03BA: // CLEAR_AREA_OF_CARS
	case 0x07D5: { // APPLY_FORCE_TO_CAR
		const int base=op==0x07D5;
		collectParams(t,6+base);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		float a[3],b[3];
		for (int i=0;i<3;++i) {
			const float x=m_params[i+base].f,y=m_params[i+base+3].f;
			if (!isfinite(x) || !isfinite(y)) return 0;
			a[i]=base || x<=y ? x : y;
			b[i]=base || x<=y ? y : x;
		}
		if (base) m_host->forceCar(m_params[0].i,a,b);
		else m_host->clearCars(a,b);
		return 0;
	}
	case 0x00A7: case 0x02C2: { // CAR_GOTO_COORDINATES[_ACCURATE]
		collectParams(t, 4);
		if (t.faulted) return 2;
		if (!m_host || !isfinite(m_params[1].f) || !isfinite(m_params[2].f) || !isfinite(m_params[3].f)) return 0;
		const int driver=m_host->driverOf(m_params[0].i);
		if (driver>1) m_host->driveTo(driver,m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f,8.f,
		                             op==0x02C2 ? DriveMode::Accurate : DriveMode::Normal,-1,-1);
		return 0;
	}
	case 0x00D9: // STORE_CAR_CHAR_IS_IN char -> car
	case 0x03C0: // STORE_CAR_CHAR_IS_IN_NO_SAVE char -> car
		collectParams(t, 1);
		storeGlobalOrLocalInt(!m_host ? 0 : m_params[0].i == 1 ? m_host->getPlayerCarHandle()
		                                                          : m_host->passengerCar(m_params[0].i));
		return 0;
	case 0x044B: // IS_CHAR_ON_FOOT char
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->doesCharExist(m_params[0].i) && !m_host->charInAnyCar(m_params[0].i));
		return 0;
	case 0x0448: // IS_CHAR_SITTING_IN_CAR char car
		collectParams(t, 2);
		updateCompareFlag(t, m_host && m_host->charInCar(m_params[0].i, m_params[1].i));
		return 0;
	case 0x039F: // TURN_CAR_TO_FACE_COORD
		collectParams(t, 3);
		if (t.faulted) return 2;
		if (m_host) m_host->faceCar(m_params[0].i, m_params[1].f, m_params[2].f);
		return 0;
	case 0x0423: // SET_CAR_TRACTION
	case 0x048B: // SET_CAR_RANDOM_ROUTE_SEED
	case 0x04BA: // SET_CAR_FORWARD_SPEED
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		if (op == 0x048B) m_host->setCarRouteSeed(m_params[0].i, m_params[1].i);
		else if (op == 0x0423) {
			const float factor=m_params[1].f;
			if (isfinite(factor)) m_host->setCarTraction(m_params[0].i,fminf(8.f,fmaxf(0.f,factor)));
		}
		else m_host->setCarForwardSpeed(m_params[0].i, m_params[1].f);
		return 0;
	case 0x05F1: // SET_CAR_ESCORT_CAR_LEFT
	case 0x05F2: // SET_CAR_ESCORT_CAR_RIGHT
	case 0x05F3: // SET_CAR_ESCORT_CAR_REAR
	case 0x05F4: // SET_CAR_ESCORT_CAR_FRONT
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host && m_params[0].i != m_params[1].i)
			m_host->carEscort(m_params[0].i, m_params[1].i, Escort(op - 0x05F1));
		return 0;
	case 0x00A8: // CAR_WANDER_RANDOMLY
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_host) m_host->carWander(m_params[0].i);
		return 0;
	case 0x00A9: // CAR_SET_IDLE
		collectParams(t, 1);
		if (!t.faulted && m_host) m_host->carIdle(m_params[0].i);
		return 0;
	case 0x03C9: // IS_CAR_VISIBLY_DAMAGED
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->carVisiblyDamaged(m_params[0].i));
		return 0;
	case 0x0496: // IS_CAR_TYRE_BURST
	case 0x04FE: // BURST_CAR_TYRE
	case 0x0699: // FIX_CAR_TYRE
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (op == 0x0496)
			updateCompareFlag(t, m_host && m_host->tyreBurst(m_params[0].i, m_params[1].i));
		else if (m_host) m_host->setTyreBurst(m_params[0].i, m_params[1].i, op == 0x04FE);
		return 0;
	case 0x0689: // POP_CAR_DOOR
	case 0x068A: // FIX_CAR_DOOR
	case 0x0697: // POP_CAR_PANEL
	case 0x0698: // FIX_CAR_PANEL
	case 0x0730: // DAMAGE_CAR_PANEL
	case 0x073C: { // DAMAGE_CAR_DOOR
		const bool pop = op == 0x0689 || op == 0x0697;
		const bool panel = op == 0x0697 || op == 0x0698 || op == 0x0730;
		collectParams(t, pop ? 3 : 2);
		if (t.faulted) return 2;
		const auto action = pop ? PartAction::Remove :
		                    (op == 0x068A || op == 0x0698) ? PartAction::Repair : PartAction::Damage;
		if (m_host) m_host->changeCarPart(m_params[0].i, panel, m_params[1].i, action, pop && m_params[2].i);
		return 0;
	}
	case 0x04E1: // POP_CAR_BOOT
	case 0x0508: // CLOSE_ALL_CAR_DOORS
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		if (op == 0x04E1) m_host->openCarDoor(m_params[0].i, 1);
		else for (int d = 0; d < 6; ++d) m_host->setDoorRatio(m_params[0].i, d, 0.f);
		return 0;
	case 0x095E: // CONTROL_CAR_DOOR
	case 0x08A6: // OPEN_CAR_DOOR_A_BIT
		collectParams(t, op == 0x095E ? 4 : 3);
		if (t.faulted) return 2;
		if (m_host && op==0x095E) {
			const int state=m_params[2].i;
			if (unsigned(state)<=4 && isfinite(m_params[3].f))
				m_host->controlDoor(m_params[0].i,m_params[1].i,state,m_params[3].f);
		} else if (m_host) m_host->setDoorRatio(m_params[0].i,m_params[1].i,m_params[2].f);
		return 0;
	case 0x08A7: // IS_CAR_DOOR_FULLY_OPEN
	case 0x09BB: // IS_CAR_DOOR_DAMAGED
	case 0x095F: { // GET_DOOR_ANGLE_RATIO
		collectParams(t, 2);
		if (t.faulted) return 2;
		const auto info = m_host ? m_host->carDoorInfo(m_params[0].i, m_params[1].i) : DoorInfo{};
		if (op == 0x095F) storeGlobalOrLocalFloat(info.ratio);
		else updateCompareFlag(t, op == 0x09BB ? info.damaged : info.missing || info.ratio >= 1.f);
		return 0;
	}
	case 0x0657: // OPEN_CAR_DOOR
		collectParams(t, 2);
		if (!t.faulted && m_host && (unsigned)m_params[1].i < 6)
			m_host->openCarDoor(m_params[0].i, m_params[1].i);
		return 0;
	case 0x04F0: // IS_CHAR_WAITING_FOR_WORLD_COLLISION
	case 0x04F1: // IS_CAR_WAITING_FOR_WORLD_COLLISION
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && (op == 0x04F0 ? m_host->charWaitingCollision(m_params[0].i)
		                                               : m_host->carWaitingCollision(m_params[0].i)));
		return 0;
	case 0x0574: // FREEZE_CAR_POSITION_AND_DONT_LOAD_COLLISION
	case 0x0587: // SET_LOAD_COLLISION_FOR_CAR_FLAG
	case 0x0575: // FREEZE_CHAR_POSITION_AND_DONT_LOAD_COLLISION
	case 0x0588: // SET_LOAD_COLLISION_FOR_CHAR_FLAG
	case 0x04D7: { // FREEZE_CHAR_POSITION
		collectParams(t, 2);
		if (t.faulted) return 2;
		const int id = m_params[0].i;
		const bool state = m_params[1].i != 0;
		if (op == 0x0574 || op == 0x0587) {
			if (m_host) {
				if (op == 0x0574) m_host->freezeCar(id, state);
				m_host->loadCarCollision(id, op == 0x0574 ? !state : state);
			}
		} else {
			if (op != 0x0588) {
				if (id == 1) m_rules.playerFrozen = state;
				else if (m_host) m_host->freezeChar(id, state);
			}
			if (op != 0x04D7) {
				const bool load = op == 0x0575 ? !state : state;
				if (id == 1) m_rules.skipPlayerCollisionLoad = !load;
				if (m_host) m_host->loadCharCollision(id, load);
			}
		}
		return 0;
	}
	case 0x0967: // START_CHAR_FACIAL_TALK
	case 0x0968: // STOP_CHAR_FACIAL_TALK
		collectParams(t, op == 0x0967 ? 2 : 1);
		if (m_host && !t.faulted) {
			if (op == 0x0968) m_host->stopFacialTalk(m_params[0].i);
			else m_host->playAnimation(m_params[0].i, {"factalk", "ped", op, m_params[1].i, 0, true, false, false, false, false, false});
		}
		return 0;
	case 0x0818: // IS_CHAR_IN_AIR
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->inAir(m_params[0].i));
		return 0;
	case 0x0597: // IS_CHAR_DUCKING
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->ducking(m_params[0].i));
		return 0;
	case 0x02D6: { // IS_CHAR_SHOOTING_IN_AREA
		collectParams(t,6);
		if (t.faulted) return 2;
		float x,y,z;
		const FireRegion box{m_params[1].f,m_params[2].f,0,m_params[3].f,m_params[4].f,0,false};
		const int h=m_params[0].i;
		if (m_host && m_params[5].i) {
			m_host->drawAreaCorner(box.x,box.y);
			m_host->drawAreaCorner(box.x,box.b);
			m_host->drawAreaCorner(box.a,box.y);
			m_host->drawAreaCorner(box.a,box.b);
		}
		updateCompareFlag(t,m_host && m_host->shooting(h) && m_host->getCharPos(h,x,y,z) && box.contains(x,y,0));
		return 0;
	}
	case 0x02EE: { // IS_PROJECTILE_IN_AREA
		collectParams(t,6);
		if (t.faulted) return 2;
		const FireRegion box{m_params[0].f,m_params[1].f,m_params[2].f,
		                     m_params[3].f,m_params[4].f,m_params[5].f,false};
		updateCompareFlag(t,m_host && m_host->projectileIn(box));
		return 0;
	}
	case 0x02E0: // IS_CHAR_SHOOTING
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,m_host && m_host->shooting(m_params[0].i));
		return 0;
	case 0x01F9: { // START_KILL_FRENZY
		char key[9]{};
		readTextLabel(t,key,sizeof key);
		collectParams(t,8);
		if (t.faulted) return 2;
		finishFrenzy(Frenzy::Failed);
		frenzy={};
		frenzy.status=m_rules.coop.script ? Frenzy::Coop : Frenzy::Running;
		frenzy.type=m_params[0].i;
		frenzy.ms=m_params[1].i;
		frenzy.remaining=m_params[2].i;
		for (int i=0;i<4;++i) frenzy.models[i]=m_params[3+i].i;
		if (frenzy.remaining<=0) { frenzy.status=Frenzy::Passed; return 0; }
		if (m_host && Inventory::supported(frenzy.type)) {
			frenzy.previous=m_host->getCharWeapon(1);
			frenzy.stored=m_host->weaponInSlot(1,Inventory::slot(frenzy.type));
			if (frenzy.stored>0) frenzy.ammo=m_host->getCharWeaponAmmo(1,frenzy.stored);
			m_host->giveCharWeapon(1,frenzy.type,9999);
			m_host->setCharWeapon(1,frenzy.type);
		}
		if (m_host && *key) m_host->printText(key,3000,0);
		return 0;
	}
	case 0x01FA: // READ_KILL_FRENZY_STATUS
		storeGlobalOrLocalInt(frenzy.status);
		return t.faulted ? 2 : 0;
	case 0x09C2: // FAIL_KILL_FRENZY
		finishFrenzy(Frenzy::Failed);
		return 0;
	case 0x09A8: { // IS_CHAR_HEAD_MISSING
		collectParams(t,1);
		if (t.faulted) return 2;
		const auto* c=m_host ? m_host->actorCombat(m_params[0].i) : nullptr;
		updateCompareFlag(t,c && c->headMissing && m_host->isCharDead(m_params[0].i));
		return 0;
	}
	case 0x0298: // GET_NUM_OF_MODELS_KILLED_BY_PLAYER
	case 0x0806: // GET_TOTAL_NUMBER_OF_PEDS_KILLED_BY_PLAYER
		collectParams(t,op==0x0298 ? 2 : 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_params[0].i ? 0 :
		                      op==0x0298 ? modelKills.count(m_params[1].i) : modelKills.total);
		return 0;
	case 0x0A3A: // IS_LAST_BUILDING_MODEL_SHOT_BY_PLAYER
	case 0x0A3B: // CLEAR_LAST_BUILDING_MODEL_SHOT_BY_PLAYER
		collectParams(t,op==0x0A3A ? 2 : 1);
		if (t.faulted) return 2;
		if (op==0x0A3A) updateCompareFlag(t,!m_params[0].i && m_host && m_rules.lastBuilding>=0 &&
		                                  m_host->buildingIndex(m_params[1].i)==m_rules.lastBuilding);
		else if (!m_params[0].i) m_rules.lastBuilding=-1;
		return 0;
	case 0x0457: // IS_PLAYER_TARGETTING_CHAR
	case 0x0458: // IS_PLAYER_TARGETTING_OBJECT
	case 0x068C: // IS_PLAYER_TARGETTING_ANYTHING
	case 0x0A0C: { // IS_PLAYER_USING_JETPACK
		const bool specific=op==0x0457 || op==0x0458;
		collectParams(t,specific ? 2 : 1);
		if (t.faulted) return 2;
		const Parent kind=op==0x0457 ? Parent::Char : op==0x0458 ? Parent::Object : Parent::None;
		const bool result=!m_params[0].i && (op==0x0A0C ?
		                  (m_host ? m_host->playerJetpack(m_rules.playerCombat.jetpack) : m_rules.playerCombat.jetpack) :
		                  m_host && m_host->playerTarget(kind,specific ? m_params[1].i : 0));
		updateCompareFlag(t,result);
		return 0;
	}
	case 0x055E: // INCREASE_PLAYER_MAX_HEALTH
	case 0x055F: // INCREASE_PLAYER_MAX_ARMOUR
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && !m_params[0].i) m_host->increasePlayerLimit(op==0x055F,m_params[1].i);
		return 0;
	case 0x0945: // GET_PLAYER_MAX_ARMOUR
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host && !m_params[0].i ? m_host->playerMaxArmour() : 0);
		return 0;
	case 0x06A2: { // GET_CAR_SPEED_VECTOR
		collectParams(t,1);
		if (t.faulted) return 2;
		float v[3]{};
		if (m_host) m_host->carVelocity(m_params[0].i,v);
		for (int i=0; i<3; ++i) m_params[i].f=v[i];
		storeParams(t,3);
		return 0;
	}
	case 0x06AC: // GET_CHAR_SPEED
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalFloat(m_host ? m_host->charSpeed(m_params[0].i) : 0.f);
		return 0;
	case 0x092E: // GET_WATER_HEIGHT_AT_COORDS
		collectParams(t,3);
		if (t.faulted) return 2;
		storeGlobalOrLocalFloat(m_host ? m_host->waterHeight(m_params[0].f,m_params[1].f,m_params[2].i!=0) : 0.f);
		return 0;
	case 0x0297: // RESET_NUM_OF_MODELS_KILLED_BY_PLAYER
		collectParams(t,1);
		if (!t.faulted && !m_params[0].i) modelKills={};
		return t.faulted ? 2 : 0;
	case 0x0321: // EXPLODE_CHAR_HEAD
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host && !m_host->isCharDead(m_params[0].i)) m_host->taskDie(m_params[0].i,true);
		return 0;
	case 0x035D: // MAKE_OBJECT_TARGETTABLE
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) {
			if (auto* o=m_host->objects.get(m_params[0].i)) o->targetable=m_params[1].i!=0;
		}
		return 0;
	case 0x04DD: // GET_CHAR_ARMOUR
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->charArmour(m_params[0].i) : 0);
		return 0;
	case 0x0851: // DAMAGE_CHAR
		collectParams(t,3);
		if (t.faulted) return 2;
		if (m_host && m_params[1].i>0) m_host->damageChar(m_params[0].i,m_params[1].i,m_params[2].i!=0);
		return 0;
	case 0x04E3: // SET_PLAYER_MOOD
		collectParams(t,3);
		if (t.faulted) return 2;
		if (!m_params[0].i) {
			m_rules.moodMs=m_params[2].i;
			m_rules.playerMood=m_rules.moodMs ? m_params[1].i : 0;
		}
		return 0;
	case 0x074E: // SET_INFORM_RESPECTED_FRIENDS
	case 0x0770: // SET_CHAR_IS_TARGET_PRIORITY
	case 0x093B: // SET_CHAR_BULLETPROOF_VEST
	case 0x0982: // SET_CHAR_FORCE_DIE_IN_CAR
	case 0x0433: // SET_CHAR_IS_CHRIS_CRIMINAL
	case 0x09A7: // SET_CHAR_DRUGGED_UP
	case 0x09B6: // SET_CHAR_WANTED_BY_POLICE
	case 0x0332: // SET_CHAR_BLEEDING
	case 0x0A27: // SET_DEATH_WEAPONS_PERSIST
	case 0x087E: // SET_CHAR_DROPS_WEAPONS_WHEN_DEAD
	case 0x0946: // SET_CHAR_USES_UPPERBODY_DAMAGE_ANIMS_ONLY
	case 0x09B5: // SET_CHAR_SIGNAL_AFTER_KILL
	case 0x02E2: // SET_CHAR_ACCURACY
	case 0x054A: // SET_CHAR_CAN_BE_SHOT_IN_VEHICLE
	case 0x06AB: // HIDE_CHAR_WEAPON_FOR_SCRIPTED_CUTSCENE
	case 0x07DD: // SET_CHAR_SHOOT_RATE
	case 0x07FE: // GIVE_MELEE_ATTACK_TO_CHAR
	case 0x081A: { // SET_CHAR_WEAPON_SKILL
		collectParams(t,(op==0x07FE || op==0x074E) ? 3 : 2);
		if (t.faulted) return 2;
		const int h=m_params[0].i, value=m_params[1].i;
		auto* c=h==1 ? &m_rules.playerCombat : m_host ? m_host->actorCombat(h) : nullptr;
		if (!c) return 0;
		switch (op) {
		case 0x074E:
			if (isfinite(m_params[1].f)) {
				c->informCustom=true;
				c->informRadius=fmaxf(0,m_params[1].f);
				const int count=m_params[2].i;
				c->informCount=count<0 ? 0 : count>255 ? 255 : count;
			}
			break;
		case 0x0770: c->priority=value!=0; break;
		case 0x093B: c->vest=value!=0; break;
		case 0x0982: c->dieInCar=value!=0; break;
		case 0x0433: c->aggressive=value!=0; break;
		case 0x09A7: c->drugged=value!=0; break;
		case 0x09B6: c->wanted=value!=0; break;
		case 0x0332: c->bleeding=value!=0; break;
		case 0x0A27: c->persistDrops=value!=0; break;
		case 0x087E: c->dropWeapon=value!=0; break;
		case 0x0946: c->upperOnly=value!=0; break;
		case 0x09B5: c->signalAfterKill=value!=0; break;
		case 0x02E2: c->accuracy=Combat::percent(value); break;
		case 0x054A: c->protectedInCar=!value; break;
		case 0x06AB: c->hideWeapon=value!=0; break;
		case 0x07DD: c->rate=Combat::percent(value); break;
		case 0x07FE:
			if ((unsigned)value<256 && (unsigned)m_params[2].i<256) {
				if (h==1) setFightingStyle(value,m_params[2].i);
				else { c->style=value; c->moves=m_params[2].i; }
			}
			break;
		case 0x081A: if ((unsigned)value<=3) c->skill=value+1; break;
		}
		return 0;
	}
	case 0x06E3: { // TASK_WEAPON_ROLL
		collectParams(t,2);
		if (t.faulted) return 2;
		Task task{};
		task.op=op;
		task.anim={"Crouch_Roll_L","ped",op,-1,8,false,false,false,false,false,false};
		if (m_params[1].i) strcpy(task.anim.name,"Crouch_Roll_R");
		submit(t,m_params[0].i,task);
		return 0;
	}
	case 0x0634: // TASK_KILL_CHAR_ON_FOOT_WHILE_DUCKING
	case 0x0637: // TASK_GO_TO_COORD_WHILE_SHOOTING
	case 0x0667: // TASK_AIM_GUN_AT_COORD
	case 0x0672: // TASK_DESTROY_CAR
	case 0x06C2: // TASK_GO_TO_COORD_WHILE_AIMING
	case 0x0713: // TASK_DRIVE_BY
	case 0x074D: // TASK_SHOOT_AT_CHAR
	case 0x07A3: // TASK_GOTO_CHAR_AIMING
	case 0x07A5: { // TASK_KILL_CHAR_ON_FOOT_TIMED
		const int count=op==0x06C2 ? 11 : op==0x0713 ? 10 : op==0x0637 ? 8 :
		                op==0x0634 || op==0x0667 ? 5 : op==0x07A3 ? 4 : op==0x0672 ? 2 : 3;
		collectParams(t,count);
		if (t.faulted) return 2;
		Task task{};
		task.op=op;
		task.aim={};
		auto& q=task.aim;
		const auto* a=m_params;
		q.ms=-1;
		q.fire=op!=0x0667 && op!=0x06C2 && op!=0x07A3;
		if (op==0x0637 || op==0x06C2 || op==0x0667) {
			for (int i=0;i<3;++i) q.point[i]=a[1+i].f;
			if (op==0x0667) q.ms=a[4].i;
			else {
				q.moving=true;
				q.mode=a[4].i;
				q.radius=a[6].f;
				q.actor=a[7].i;
				if (op==0x06C2) for (int i=0;i<3;++i) q.offset[i]=a[8+i].f;
			}
		} else if (op==0x0713) {
			q.actor=a[1].i>0 ? a[1].i : 0;
			q.car=!q.actor && a[2].i>0 ? a[2].i : 0;
			for (int i=0;i<3;++i) q.point[i]=a[3+i].f;
			q.radius=a[6].f;
			q.mode=a[9].i;
            q.driveStyle=unsigned(a[7].i)<=8 ? a[7].i : 8;
            q.rightSeat=a[8].i!=0;
		} else if (op==0x0672) q.car=a[1].i;
		else {
			q.actor=a[1].i;
			if (op==0x07A3) { q.moving=true; q.radius=a[3].f; q.mode=4; }
			if (op==0x074D || op==0x07A5) q.ms=a[2].i;
		}
		for (int i=0;i<3;++i) if (!isfinite(q.point[i]) || !isfinite(q.offset[i])) return 0;
		if (!isfinite(q.radius) || (op==0x0672 && q.car<=0) ||
		    (op!=0x0672 && op!=0x0713 && op!=0x0667 && q.actor<=0)) return 0;
		submit(t,a[0].i,task);
		return 0;
	}
	case 0x0647: // CLEAR_LOOK_AT
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_params[0].i==-1) {
			Task task{};
			task.op=op;
			submit(t,-1,task);
		} else clearLook(m_params[0].i);
		return 0;
	case 0x05BF: case 0x05C0: case 0x0655: case 0x06A9: // TASK_LOOK_AT_*
	case 0x0677: // TASK_CHAT_WITH_CHAR
	case 0x0729: // TASK_USE_MOBILE_PHONE
	case 0x0688: // TASK_TOGGLE_PED_THREAT_SCANNER
	case 0x04EB: case 0x05C5: // TASK_TOGGLE_DUCK / TASK_DUCK
	case 0x05BB: case 0x0673: case 0x06A5: // Fall or dive and get up
	case 0x078F: case 0x07E1: case 0x085B: // Climb / swim / hold position
	case 0x05BC: case 0x05BD: // TASK_JUMP / TASK_TIRED
	case 0x07A7: // TASK_JETPACK
	case 0x05BE: case 0x0762: // TASK_DIE / TASK_DEAD
	case 0x05C1: // TASK_SAY
	case 0x05C2: case 0x05C7: // TASK_SHAKE_FIST / TASK_USE_ATM
	case 0x06B0: // TASK_SIT_DOWN
	case 0x05C3: case 0x05C8: // TASK_COWER / TASK_SCRATCH_HEAD
	case 0x05C4: // TASK_HANDS_UP
	case 0x0A1D: // TASK_HAND_GESTURE
	case 0x0635: // TASK_AIM_GUN_AT_CHAR
	case 0x0668: // TASK_SHOOT_AT_COORD
	case 0x05C9: // TASK_LOOK_ABOUT
	case 0x099F: // TASK_SET_IGNORE_WEAPON_RANGE_FLAG
	case 0x07BC: // TASK_SET_CHAR_DECISION_MAKER
	case 0x074C: // TASK_USE_ATTRACTOR
	case 0x06E1: // TASK_CAR_MISSION
	case 0x05D2: // TASK_CAR_DRIVE_WANDER
	case 0x06A8: // TASK_GOTO_CHAR_OFFSET
	case 0x05DD: // TASK_SMART_FLEE_CHAR
	case 0x0622: // TASK_LEAVE_CAR_IMMEDIATELY
	case 0x05B9: case 0x05BA: // TASK_PAUSE / STAND_STILL
	case 0x05CF: // TASK_LEAVE_CAR_AND_FLEE
	case 0x0676: // TASK_SHUFFLE_TO_NEXT_CAR_SEAT
	case 0x072B: // TASK_WARP_CHAR_INTO_CAR_AS_PASSENGER
	case 0x05CA: case 0x05CB: case 0x05CD: case 0x072A: // Enter or leave a car
	case 0x05D1: // TASK_CAR_DRIVE_TO_COORD
	case 0x05D3: case 0x05F5: case 0x0603: // Go straight / follow path / any means
	case 0x05DE: case 0x0638: // TASK_WANDER_STANDARD / TASK_STAY_IN_SAME_PLACE
	case 0x05D4: case 0x0639: case 0x06BA: // Heading / face actor or point
	case 0x06E4: // TASK_CHAR_ARREST_CHAR
	case 0x05E2: { // TASK_KILL_CHAR_ON_FOOT
		const int count = op == 0x05D1 ? 9 : (op == 0x05CF || op == 0x06A9 || op == 0x06A8 || op == 0x0668) ? 5 :
		                  (op == 0x07A7 || op == 0x05DE || op == 0x05BE || op == 0x0762 || op == 0x05C3 || op == 0x05C8 || op == 0x05C2 || op == 0x05C7) ? 1 :
		                  (op == 0x05D3 || op == 0x05F5 || op == 0x0603 || op == 0x06E1) ? 6 :
		                  (op == 0x07E1 || op == 0x05CA || op == 0x06BA || op == 0x05D2 || op == 0x05DD ||
		                   op == 0x0677 || op == 0x0688 || op == 0x0673) ? 4 :
		                  (op == 0x072B || op == 0x0635 || op == 0x05BB || op == 0x05CB || op == 0x05BF || op == 0x05C0 || op == 0x0655) ? 3 : 2;
		collectParams(t, count);
		if (t.faulted) return 2;
		Task task{};
		task.op = op;
		for (int i = 1; i < count; ++i) task.args[i - 1] = m_params[i];
		if (op == 0x05CA || op == 0x05CB) {
			task.args[3].i = t.nextMove;
			t.nextMove = 0;
		}
		submit(t, m_params[0].i, task);
		return 0;
	}
	case 0x0648: // SET_FOLLOW_NODE_THRESHOLD_DISTANCE
	case 0x09F4: // IGNORE_HEIGHT_DIFFERENCE_FOLLOWING_NODES
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && m_params[0].i>0) {
			if (op==0x09F4) m_host->actorPolicy(m_params[0].i,op,m_params[1].i!=0);
			else if (isfinite(m_params[1].f)) m_host->followRange(m_params[0].i,m_params[1].f);
		}
		return 0;
	case 0x0823: // TASK_GREET_PARTNER
	case 0x06C7: // TASK_CAR_TEMP_ACTION
	case 0x05D9: // TASK_GOTO_CHAR
	case 0x05DA: // TASK_FLEE_POINT
	case 0x05DB: // TASK_FLEE_CHAR
	case 0x05DC: // TASK_SMART_FLEE_POINT
	case 0x0633: // TASK_LEAVE_ANY_CAR
	case 0x0751: // TASK_FLEE_CHAR_ANY_MEANS
	case 0x0772: // TASK_GOTO_CAR
	case 0x0850: // TASK_FOLLOW_FOOTSTEPS
	case 0x0859: // TASK_WALK_ALONGSIDE_CHAR
	case 0x0A2E: { // TASK_FOLLOW_PATH_NODES_TO_COORD_WITH_RADIUS
		const int count=op==0x0633 ? 1 : (op==0x0850 || op==0x0859) ? 2 :
		                (op==0x05DA || op==0x05DC) ? 6 : op==0x0751 ? 8 : op==0x0A2E ? 7 : 4;
		collectParams(t,count);
		if (t.faulted) return 2;
		Task task{};
		task.op=op;
		for (int i=1;i<count;++i) task.args[i-1]=m_params[i];
		submit(t,m_params[0].i,task);
		return 0;
	}
	case 0x04B9: { // GET_CLOSEST_STRAIGHT_ROAD
		collectParams(t,5);
		if (t.faulted) return 2;
		float out[7]{};
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
		const float lo=m_params[3].f,hi=m_params[4].f;
		const bool found=m_host && fabsf(x)<=4096 && fabsf(y)<=4096 && fabsf(z)<=4096 &&
		                 lo>=0 && hi>=lo && isfinite(hi) && m_host->straightRoad(x,y,z,lo,hi,out);
		updateCompareFlag(t,found);
		for (int i=0;i<7;++i) m_params[i].f=found ? out[i] : 0;
		storeParams(t,7);
		return 0;
	}
	case 0x02C1: // GET_CLOSEST_CAR_NODE
	case 0x03D3: // GET_CLOSEST_CAR_NODE_WITH_HEADING
	case 0x04D3: // GET_NTH_CLOSEST_CAR_NODE
	case 0x06F8: { // GET_NTH_CLOSEST_CAR_NODE_WITH_HEADING
		const bool nth=op==0x04D3 || op==0x06F8;
		collectParams(t,nth ? 4 : 3);
		if (t.faulted) return 2;
		float out[4]{};
		const int rank=nth && m_params[3].i>0 ? m_params[3].i : 1;
		const bool found=m_host && rank<=16 && isfinite(m_params[0].f) && isfinite(m_params[1].f) &&
		                 isfinite(m_params[2].f) && m_host->closestRoad(m_params[0].f,m_params[1].f,m_params[2].f,rank,out);
		updateCompareFlag(t,found);
		for (int i=0;i<3;++i) storeGlobalOrLocalFloat(out[i]);
		if (op==0x03D3 || op==0x06F8) storeGlobalOrLocalFloat(out[3]);
		return 0;
	}
	case 0x05D6: // FLUSH_ROUTE
	case 0x0754: { // FLUSH_PATROL_ROUTE
		flushRoute(t,op==0x0754);
		return 0;
	}
	case 0x05D7: // EXTEND_ROUTE
	case 0x0755: { // EXTEND_PATROL_ROUTE
		collectParams(t,3);
		if (t.faulted) return 2;
		const RoutePoint p{m_params[0].f,m_params[1].f,m_params[2].f};
		PatrolClip labels{};
		if (op==0x0755) {
			readTextLabel(t,labels.anim,sizeof labels.anim);
			if (!t.faulted) readTextLabel(t,labels.block,sizeof labels.block);
			if (t.faulted) return 2;
		}
		if (isfinite(p.x) && isfinite(p.y) && isfinite(p.z)) extendRoute(t,p,op==0x0755 ? &labels : nullptr);
		return 0;
	}
	case 0x05D8: // TASK_FOLLOW_POINT_ROUTE
	case 0x0817: // TASK_FOLLOW_PATROL_ROUTE
	case 0x06BB: // TASK_DRIVE_POINT_ROUTE
	case 0x07E7: { // TASK_DRIVE_POINT_ROUTE_ADVANCED
		collectParams(t,op==0x07E7 ? 6 : 3);
		if (t.faulted) return 2;
		auto* path=routeBuilder(t,op==0x0817);
		if (!path) return 0;
		Task task{};
		task.op=op;
		task.route={path,0,0,0,0,-1,-1,DriveMode::Normal};
		if (op==0x06BB || op==0x07E7) {
			task.route.car=m_params[1].i;
			task.route.speed=m_params[2].f;
			if (!isfinite(task.route.speed) || task.route.speed<=0) return 0;
			if (op==0x07E7) {
				if (unsigned(m_params[3].i)<=3) task.route.driveMode=DriveMode(m_params[3].i);
				if (unsigned(m_params[4].i)<=32767) task.route.model=m_params[4].i;
				if (unsigned(m_params[5].i)<=6) task.route.style=m_params[5].i;
			}
		} else {
			task.route.move=m_params[1].i;
			task.route.mode=m_params[2].i;
		}
		submit(t,m_params[0].i,task);
		return 0;
	}
	case 0x0687: // CLEAR_CHAR_TASKS char
	case 0x0792: // CLEAR_CHAR_TASKS_IMMEDIATELY char
		collectParams(t, 1);
		if (t.faulted) return 2;
		clearActorTasks(m_params[0].i,op==0x0792);
		return 0;
	case 0x0449: // IS_CHAR_SITTING_IN_ANY_CAR
	case 0x00DF: // IS_CHAR_IN_ANY_CAR char
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->charInAnyCar(m_params[0].i));
		return 0;
	case 0x00DB: // IS_CHAR_IN_CAR char car
		collectParams(t, 2);
		updateCompareFlag(t, m_host && m_host->charInCar(m_params[0].i, m_params[1].i));
		return 0;
	case 0x00DD: // IS_CHAR_IN_MODEL
	case 0x0137: // IS_CAR_MODEL
	case 0x02F2: // IS_CHAR_MODEL
	case 0x0441: // GET_CAR_MODEL
	case 0x0665: { // GET_CHAR_MODEL
		const bool query = op == 0x0441 || op == 0x0665;
		collectParams(t, query ? 1 : 2);
		if (t.faulted) return 2;
		const int id = m_params[0].i;
		int model = -1;
		if (m_host) {
			if (op == 0x00DD) model = m_host->occupiedVehicle(id).model;
			else if (op == 0x0137 || op == 0x0441) model = m_host->carInfo(id).model;
			else model = id==1 ? (m_rules.playerRemoved ? -1 : m_rules.playerModel) : m_host->charModel(id);
		}
		if (query) storeGlobalOrLocalInt(model);
		else updateCompareFlag(t, model >= 0 && model == m_params[1].i);
		return 0;
	}
	case 0x047A: // IS_CHAR_ON_ANY_BIKE
	case 0x04A7: // IS_CHAR_IN_ANY_BOAT
	case 0x04A9: // IS_CHAR_IN_ANY_HELI
	case 0x04AB: // IS_CHAR_IN_ANY_PLANE
	case 0x04C8: // IS_CHAR_IN_FLYING_VEHICLE
	case 0x056C: // IS_CHAR_IN_ANY_POLICE_VEHICLE
	case 0x0602: // IS_CHAR_IN_TAXI
	case 0x09AE: { // IS_CHAR_IN_ANY_TRAIN
		collectParams(t, 1);
		if (t.faulted) return 2;
		const auto car = m_host ? m_host->occupiedVehicle(m_params[0].i) : VehicleInfo{};
		bool match = false;
		switch (op) {
		case 0x047A: match = car.kind == VehicleInfo::Bike; break;
		case 0x04A7: match = car.kind == VehicleInfo::Boat; break;
		case 0x04A9: match = car.kind == VehicleInfo::Heli; break;
		case 0x04AB: match = car.kind == VehicleInfo::Plane; break;
		case 0x04C8: match = car.kind == VehicleInfo::Heli || car.kind == VehicleInfo::Plane; break;
		case 0x056C: match = TrafficRules::policeModel(car.model); break;
		case 0x0602: match = car.model == 420 || car.model == 438; break;
		case 0x09AE: match = car.kind == VehicleInfo::Train; break;
		}
		updateCompareFlag(t, match);
		return 0;
	}
	case 0x0327: // GET_RANDOM_CAR_OF_TYPE_IN_AREA
	case 0x053E: // GET_RANDOM_CAR_OF_TYPE_IN_AREA_NO_SAVE
	case 0x073E: // GET_RANDOM_CAR_IN_SPHERE_NO_SAVE
	case 0x09C0: { // GET_RANDOM_CAR_OF_TYPE_IN_ANGLED_AREA_NO_SAVE
		const bool angled=op==0x09C0;
		const int count=angled ? 6 : 5;
		collectParams(t,count);
		if (t.faulted) return 2;
		for (int i=0;i<count-1;++i) if (!isfinite(m_params[i].f)) {
			storeGlobalOrLocalInt(-1);
			return 0;
		}
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f,w=m_params[3].f;
		const AngledArea area(x,y,0,z,w,0,angled ? m_params[4].f : 0,false);
		CarSearch query{m_params[count-1].i,x,y,z,w,op==0x073E,angled ? &area : nullptr};
		if (!angled && !query.sphere) {
			query.x=fminf(x,z); query.y=fminf(y,w);
			query.z=fmaxf(x,z); query.last=fmaxf(y,w);
		}
		const bool valid=(!angled || area.valid()) && (!query.sphere || w>=0);
		storeGlobalOrLocalInt(valid && m_host ? m_host->randomCar(query,nextRand(),op==0x0327) : -1);
		return 0;
	}
	case 0x0763: // SET_CAR_AS_MISSION_CAR
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->claimCar(m_params[0].i);
		return 0;
	case 0x03C5: { // CREATE_RANDOM_CAR_FOR_CAR_PARK
		collectParams(t,4);
		if (t.faulted) return 2;
		for (int i=0;i<4;++i) if (!isfinite(m_params[i].f)) return 0;
		CarGenerator g{};
		g.x=m_params[0].f; g.y=m_params[1].f; g.z=m_params[2].f; g.heading=m_params[3].f;
		g.modelId=g.prim=g.sec=-1;
		g.parkingLot=t.mapScript==Thread::CarPark;
		if (m_host && g.z<-100.f) {
			float x,y,z;
			m_host->getPlayerPos(x,y,z);
			g.z=m_host->getGroundZ(g.x,g.y,z);
		}
		if (m_host) m_host->parkRandomCar(g);
		return 0;
	}
	case 0x0810: { // GET_PARKING_NODE_IN_AREA
		collectParams(t,6);
		if (t.faulted) return 2;
		ParkingSearch box{};
		bool valid=true;
		for (int i=0;i<3;++i) {
			const float a=m_params[i].f,b=m_params[i+3].f;
			box.lo[i]=fminf(a,b); box.hi[i]=fmaxf(a,b);
			box.center[i]=a*.5f+b*.5f;
			valid=valid && isfinite(a) && isfinite(b);
		}
		if (valid && m_host) m_host->parkingNode(box);
		for (float v:box.result) storeGlobalOrLocalFloat(v);
		return 0;
	}
	case 0x09E1: // GET_CAR_MODEL_VALUE
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->modelValue(m_params[0].i) : 0);
		return 0;
	case 0x08EC: // GET_VEHICLE_CLASS
	case 0x0969: // IS_BIG_VEHICLE
	case 0x096E: // IS_CAR_LOW_RIDER
	case 0x096F: // IS_CAR_STREET_RACER
	case 0x020D: // IS_CAR_UPRIGHT
	case 0x0495: // IS_CAR_ON_FIRE
	case 0x02F8: // GET_CAR_FORWARD_X
	case 0x02F9: // GET_CAR_FORWARD_Y
	case 0x03F3: { // GET_CAR_COLOURS
		collectParams(t, 1);
		if (t.faulted) return 2;
		const auto car = m_host ? m_host->carInfo(m_params[0].i) : VehicleInfo{};
		if (op==0x08EC) storeGlobalOrLocalInt(car.carClass);
		else if (op==0x0969) updateCompareFlag(t,(car.modelFlags & 8)!=0);
		else if (op==0x096E) updateCompareFlag(t,(car.handlingFlags & 0x02000000)!=0);
		else if (op==0x096F) updateCompareFlag(t,(car.handlingFlags & 0x04000000)!=0);
		else if (op == 0x020D) {
			// A pose is also available immediately after SET_CAR_ROLL.
			ObjectPose pose{};
			if (m_host && m_host->carPose(m_params[0].i,pose)) {
				const auto& up=pose.basis[2];
				updateCompareFlag(t,up[2]>0 && 3*up[2]*up[2]>up[0]*up[0]+up[1]*up[1]);
			} else updateCompareFlag(t,car.upZ>.5f);
		}
		else if (op == 0x0495) updateCompareFlag(t, car.burning || (m_params[0].i>0 && effects.attached(-m_params[0].i)));
		else if (op == 0x03F3) {
			m_params[0].i = car.primary;
			m_params[1].i = car.secondary;
			storeParams(t, 2);
		} else storeGlobalOrLocalFloat(op == 0x02F8 ? car.forwardX : car.forwardY);
		return 0;
	}
	case 0x0494: { // GET_POSITION_OF_ANALOGUE_STICKS
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int pad = m_params[0].i;
		for (int i = 0; i < 4; ++i) m_params[i].i = 0;
		if (m_host) m_host->readSticks(pad, m_params[0].i, m_params[1].i, m_params[2].i, m_params[3].i);
		storeParams(t, 4);
		return 0;
	}
	case 0x036A: // WARP_CHAR_INTO_CAR char car
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host && m_host->canWarpDriver(m_params[0].i,m_params[1].i)) {
			// WarpCharIntoCar flushes the old task before seating the driver.
			const int actor=m_params[0].i, car=m_params[1].i;
			clearActorTasks(actor);
			m_host->taskEnterDriver(actor,car,-1,true);
		}
		return 0;
	case 0x00E2: // GET_PAD_STATE
		collectParams(t,2);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->padState(m_params[0].i,m_params[1].i) : 0);
		return 0;
	case 0x09FA: // HAS_GAME_JUST_RETURNED_FROM_FRONTEND
		updateCompareFlag(t,m_menuReturned);
		return 0;
	case 0x03D8: // ACTIVATE_SAVE_MENU
		m_saveMenuRequested = true;
		return 0;
	case 0x03D9: // HAS_SAVE_GAME_FINISHED checks display, not a successful write
		updateCompareFlag(t,!m_saveMenuRequested);
		return 0;
	case 0x0960: // SET_PLAYER_DISPLAY_VITAL_STATS_BUTTON
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_params[0].i == 0 || m_params[0].i == 1) m_rules.vitalStats = m_params[1].i != 0;
		return 0;
	case 0x0A2B: // IS_WIDESCREEN_ON_IN_OPTIONS
		updateCompareFlag(t,m_host && m_host->widescreenOption());
		return 0;
	case 0x0A4B: // IS_PC_USING_JOYPAD
		updateCompareFlag(t,m_host && m_host->usingJoypad());
		return 0;
	case 0x0A48: // ALLOW_PAUSE_IN_WIDESCREEN
		collectParams(t,1);
		if (t.faulted) return 2;
		m_rules.pauseInWidescreen = m_params[0].i != 0;
		return 0;
	case 0x00E1: // IS_BUTTON_PRESSED pad button
		collectParams(t, 2);
		updateCompareFlag(t, m_host && m_host->isButtonPressed(m_params[0].i, m_params[1].i));
		return 0;

	// --- Locate / Area Checks -----------------------------------------------
	// CRunningScript::LocateCharCommand. Each triplet is any means,
	// on foot, in vehicle. The mode always describes the first actor.
	case 0x00F2: case 0x00F3: case 0x00F4:
	case 0x0104: case 0x0105: case 0x0106:
	case 0x0202: case 0x0203: case 0x0204:
	case 0x0205: case 0x0206: case 0x0207:
	case 0x0471: case 0x0472: case 0x0473:
	case 0x0474: case 0x0475: case 0x0476: {
		const Parent target = op >= 0x0471 ? Parent::Object : op >= 0x0202 ? Parent::Car : Parent::Char;
		const int base = target == Parent::Object ? 0x0471 : target == Parent::Car ? 0x0202 : 0x00F2;
		const int stride = target == Parent::Char ? 0x12 : 3;
		const bool xyz = op >= base + stride;
		return spatial(Parent::Char, target, xyz ? 3 : 2, op - base - (xyz ? stride : 0), false, false);
	}
	case 0x00EC: case 0x00ED: case 0x00EE: // LOCATE_CHAR
	case 0x00EF: case 0x00F0: case 0x00F1: // LOCATE_STOPPED_CHAR
	case 0x00FE: case 0x00FF: case 0x0100:
	case 0x0101: case 0x0102: case 0x0103: {
		const bool xyz = op >= 0x00FE;
		const int variant = op - (xyz ? 0x00FE : 0x00EC);
		return spatial(Parent::Char, Parent::None, xyz ? 3 : 2, variant % 3, false, variant >= 3);
	}
	case 0x05F6: case 0x05F7: case 0x05F8: // IS_CHAR_IN_ANGLED_AREA_2D, on foot, in car
	case 0x05F9: case 0x05FA: case 0x05FB: // stopped variants
	case 0x05FC: case 0x05FD: case 0x05FE: // IS_CHAR_IN_ANGLED_AREA_3D, on foot, in car
	case 0x05FF: case 0x0600: case 0x0601: // stopped variants
	case 0x072D: case 0x072E: // IS_FLAME_IN_ANGLED_AREA_2D / 3D
	case 0x08E3: case 0x08E4: { // IS_OBJECT_IN_ANGLED_AREA_2D / 3D
		const bool flame=op==0x072D || op==0x072E;
		const bool object=op==0x08E3 || op==0x08E4;
		const bool xyz=flame ? op==0x072E : object ? op==0x08E4 : op>=0x05FC;
		const int dims=xyz ? 3 : 2;
		const int first=flame ? 0 : 1;
		collectParams(t,first+2*dims+2);
		if (t.faulted) return 2;
		const auto* a=&m_params[first];
		const auto* b=a+dims;
		const AngledArea region(a[0].f,a[1].f,xyz ? a[2].f : 0.f,
		                        b[0].f,b[1].f,xyz ? b[2].f : 0.f,b[dims].f,xyz);
		bool inside=false;
		if (region.valid()) {
			if (flame) {
				inside=effects.hasFlame(region,m_host ? m_host->objectArea() : 0);
				if (!inside && m_host) {
					FireRegion query{};
					query.angled=&region;
					inside=m_host->extraFires(query,effects)>0;
				}
			} else {
				const int id=m_params[0].i;
				float p[3];
				inside=position(object ? Parent::Object : Parent::Char,id,p) &&
				       region.contains(p[0],p[1],p[2]+(t.mapScript==Thread::Gates && id==1 ? .9f : 0.f));
				if (inside && !object) {
					const int variant=op-(xyz ? 0x05FC : 0x05F6);
					const int mode=variant%3;
					if (mode) inside=m_host->charInAnyCar(id)==(mode==2);
					if (inside && variant>=3) inside=m_host->charStopped(id);
				}
			}
			if (m_host && b[dims+1].i) {
				// AngledRect::HighlightWithMarkers, using the four transient DS rings.
				const float scale=region.width/sqrtf(region.lengthSq);
				const float ox=-region.dy*scale, oy=region.dx*scale;
				m_host->drawAreaCorner(region.x,region.y);
				m_host->drawAreaCorner(b[0].f,b[1].f);
				m_host->drawAreaCorner(b[0].f+ox,b[1].f+oy);
				m_host->drawAreaCorner(region.x+ox,region.y+oy);
			}
		}
		updateCompareFlag(t,inside);
		return 0;
	}
	case 0x00A3: case 0x00A4: // IS_CHAR_IN_AREA
		return spatial(Parent::Char, Parent::None, op == 0x00A3 ? 2 : 3, 0, true, false);
	case 0x01A1: case 0x01A2: case 0x01A3: case 0x01A4: case 0x01A5:
	case 0x01A6: case 0x01A7: case 0x01A8: case 0x01A9: case 0x01AA: {
		const bool xyz = op >= 0x01A6;
		const int variant = 1 + op - (xyz ? 0x01A6 : 0x01A1);
		return spatial(Parent::Char, Parent::None, xyz ? 3 : 2, variant % 3, true, variant >= 3);
	}
	case 0x00B0: case 0x00B1: // IS_CAR_IN_AREA
	case 0x01AB: case 0x01AC: // IS_CAR_STOPPED_IN_AREA
		return spatial(Parent::Car, Parent::None, op == 0x00B0 || op == 0x01AB ? 2 : 3, 0, true, op >= 0x01AB);
	case 0x01AD: case 0x01AE: // LOCATE_CAR / LOCATE_STOPPED_CAR
	case 0x01AF: case 0x01B0:
		return spatial(Parent::Car, Parent::None, op >= 0x01AF ? 3 : 2, 0, false, op == 0x01AE || op == 0x01B0);
	case 0x04E5: case 0x04E6: // LOCATE_OBJECT
	case 0x04E9: case 0x04EA: // IS_OBJECT_IN_AREA
		return spatial(Parent::Object, Parent::None, op == 0x04E5 || op == 0x04E9 ? 2 : 3, 0, op >= 0x04E9, false);

	// --- Vehicles -----------------------------------------------------------
	case 0x07C0: // REQUEST_CAR_RECORDING
	case 0x07C1: // HAS_CAR_RECORDING_BEEN_LOADED
	case 0x0873: // REMOVE_CAR_RECORDING
	case 0x060E: // IS_PLAYBACK_GOING_ON_FOR_CAR
	case 0x05EC: // STOP_PLAYBACK_RECORDED_CAR
	case 0x06C5: // SKIP_TO_END_AND_STOP_PLAYBACK_RECORDED_CAR
	case 0x05ED: // PAUSE_PLAYBACK_RECORDED_CAR
	case 0x05EE: // UNPAUSE_PLAYBACK_RECORDED_CAR
	case 0x099B: { // CHANGE_PLAYBACK_TO_USE_AI
		collectParams(t, 1);
		if (t.faulted) return 0;
		const int id = m_params[0].i;
		if (op == 0x07C1) updateCompareFlag(t, m_host && m_host->recordingLoaded(id));
		else if (op == 0x060E) updateCompareFlag(t, m_host && m_host->playingRecording(id));
		else if (m_host) {
			if (op == 0x07C0) m_host->requestRecording(id);
			else if (op == 0x0873) m_host->removeRecording(id);
			else if (op == 0x099B) m_host->playbackAI(id);
			else if (op == 0x05ED || op == 0x05EE) m_host->pausePlayback(id, op == 0x05ED);
			else m_host->stopPlayback(id, op == 0x06C5);
		}
		return 0;
	}
	case 0x05EB: // START_PLAYBACK_RECORDED_CAR
	case 0x0705: // START_PLAYBACK_RECORDED_CAR_USING_AI
	case 0x085E: // START_PLAYBACK_RECORDED_CAR_LOOPED
	case 0x06FD: // SET_PLAYBACK_SPEED
	case 0x0706: // SKIP_IN_PLAYBACK_RECORDED_CAR
	case 0x0519: { // FREEZE_CAR_POSITION
		collectParams(t, 2);
		if (t.faulted || !m_host) return 0;
		const int car = m_params[0].i;
		if (op == 0x06FD) m_host->playbackSpeed(car, m_params[1].f);
		else if (op == 0x0706) m_host->skipPlayback(car, m_params[1].f);
		else if (op == 0x0519) m_host->freezeCar(car, m_params[1].i != 0);
		else m_host->startPlayback(car, m_params[1].i, op == 0x085E, op == 0x0705);
		return 0;
	}
	case 0x00A5: { // CREATE_CAR modelId x y z -> handle
		collectParams(t, 4);
		const int h = m_host ? m_host->createCar(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f) : 0;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x00A6: // DELETE_CAR handle
		collectParams(t, 1);
		if (m_host) m_host->deleteCar(m_params[0].i);
		return 0;
	case 0x01C3: // MARK_CAR_AS_NO_LONGER_NEEDED handle
		collectParams(t, 1);
		if (m_host) m_host->releaseCar(m_params[0].i);
		return 0;
	case 0x09D0: // IS_VEHICLE_ON_ALL_WHEELS
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->allWheelsDown(m_params[0].i));
		return 0;
	case 0x09D1: // DOES_PICKUP_EXIST
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->doesPickupExist(m_params[0].i));
		return 0;
	case 0x0119: // IS_CAR_DEAD handle
		collectParams(t, 1);
		updateCompareFlag(t, !m_host || m_host->isCarDead(m_params[0].i));
		return 0;
	case 0x01EC: // SET_CAR_HEAVY
	case 0x099A: // SET_CAR_COLLISION
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) {
			if (op==0x01EC) m_host->setCarHeavy(m_params[0].i,m_params[1].i!=0);
			else m_host->setCarCollision(m_params[0].i,m_params[1].i!=0);
		}
		return 0;
	case 0x06A3: // GET_CAR_MASS
		collectParams(t,1);
		if (t.faulted) return 2;
		storeGlobalOrLocalFloat(m_host ? m_host->carMass(m_params[0].i) : 0);
		return 0;
	case 0x088C: // SET_CAR_COORDINATES_NO_OFFSET
	case 0x07DA: // ADD_TO_CAR_ROTATION_VELOCITY
	case 0x07DB: { // SET_CAR_ROTATION_VELOCITY
		collectParams(t,4);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		const int h=m_params[0].i;
		const float v[]={m_params[1].f,m_params[2].f,m_params[3].f};
		for (float n:v) if (!isfinite(n)) return 0;
		if (op==0x088C) {
			for (float n:v) if (fabsf(n)>32767.f) return 0;
			m_host->setCarExact(h,v[0],v[1],v[2]);
		} else {
			ObjectPose p{};
			if (!m_host->carPose(h,p)) return 0;
			float world[3];
			for (int j=0;j<3;++j) {
				world[j]=v[0]*p.basis[0][j]+v[1]*p.basis[1][j]+v[2]*p.basis[2][j];
				if (!isfinite(world[j])) return 0;
			}
			m_host->setCarTurn(h,world,op==0x07DA);
		}
		return 0;
	}
	case 0x06BE: // GET_CAR_ROLL
	case 0x0731: // SET_CAR_ROLL
	case 0x077D: // GET_CAR_PITCH
	case 0x083F: // GET_CAR_UPRIGHT_VALUE
	case 0x07C5: // GET_VEHICLE_QUATERNION
	case 0x07C6: { // SET_VEHICLE_QUATERNION
		collectParams(t,op==0x07C6 ? 5 : op==0x0731 ? 2 : 1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		ObjectPose p{};
		const bool valid=m_host && m_host->carPose(h,p);
		if (op==0x07C5) {
			float q[4]={0,0,0,1};
			if (valid) p.quaternion(q);
			for (float n:q) storeGlobalOrLocalFloat(n);
		} else if (op==0x07C6) {
			if (valid && p.setQuaternion(m_params[1].f,m_params[2].f,m_params[3].f,m_params[4].f))
				m_host->setCarOrientation(h,p);
		} else if (op==0x083F) storeGlobalOrLocalFloat(valid ? p.basis[2][2] : 0);
		else if (op==0x077D) {
			const auto& f=p.basis[1];
			const float horizontal=f[0]*f[0]+f[1]*f[1];
			const float pitch=!valid ? 0 : horizontal<1.e-10f ? (f[2]<0 ? -90.f : 90.f) :
				atan2f(f[2],sqrtf(horizontal))*RAD_TO_DEG;
			storeGlobalOrLocalFloat(pitch);
		} else {
			auto& r=p.basis[0];
			auto& u=p.basis[2];
			// At vertical pitch the two Z projections vanish. Use world X
			// as the roll reference so repeated commands remain absolute.
			const float roll=!valid ? 0 : r[2]*r[2]+u[2]*u[2]<1.e-10f ?
				atan2f(p.basis[1][2]*r[1],r[0]) : atan2f(-r[2],u[2]);
			if (op==0x06BE) storeGlobalOrLocalFloat(roll*RAD_TO_DEG);
			else if (valid && isfinite(m_params[1].f)) {
				// Rotate about the existing forward axis, preserving pitch and heading.
				const float delta=remainderf(m_params[1].f,360.f)*DEG_TO_RAD-roll;
				const float cs=cosf(delta), sn=sinf(delta);
				for (int j=0;j<3;++j) {
					const float old=r[j];
					r[j]=cs*old-sn*u[j];
					u[j]=sn*old+cs*u[j];
				}
				m_host->setCarOrientation(h,p);
			}
		}
		return 0;
	}
	case 0x00AA: { // GET_CAR_COORDINATES handle -> x y z
		collectParams(t, 1);
		float x = 0, y = 0, z = 0;
		if (m_host) m_host->getCarPos(m_params[0].i, x, y, z);
		m_params[0].f = x; m_params[1].f = y; m_params[2].f = z;
		storeParams(t, 3);
		return 0;
	}
	case 0x00AB: // SET_CAR_COORDINATES handle x y z
		collectParams(t, 4);
		if (m_host) m_host->setCarPos(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f);
		if (m_host && (m_host->mounted || m_host->linked)) m_host->updateAttachments();
		return 0;
	case 0x0174: // GET_CAR_HEADING handle -> deg
		collectParams(t, 1);
		storeGlobalOrLocalFloat(m_host ? m_host->getCarHeading(m_params[0].i) : 0.0f);
		return 0;
	case 0x0175: // SET_CAR_HEADING handle deg
		collectParams(t, 2);
		if (m_host) m_host->setCarHeading(m_params[0].i, m_params[1].f);
		if (m_host && (m_host->mounted || m_host->linked)) m_host->updateAttachments();
		return 0;
	case 0x0224: // SET_CAR_HEALTH handle hp
		collectParams(t, 2);
		if (m_host) m_host->setCarHealth(m_params[0].i, m_params[1].i);
		return 0;
	case 0x0227: // GET_CAR_HEALTH handle -> hp
		collectParams(t, 1);
		storeGlobalOrLocalInt(m_host ? m_host->getCarHealth(m_params[0].i) : 0);
		return 0;
	case 0x021B: // SET_TARGET_CAR_FOR_MISSION_GARAGE
	case 0x0299: // ACTIVATE_GARAGE
	case 0x02B9: // DEACTIVATE_GARAGE
	case 0x02FA: // CHANGE_GARAGE_TYPE
	case 0x0360: // OPEN_GARAGE
	case 0x0361: // CLOSE_GARAGE
	case 0x03B0: // IS_GARAGE_OPEN
	case 0x03B1: // IS_GARAGE_CLOSED
	case 0x093A: { // SET_GARAGE_RESPRAY_FREE
		char label[9];
		readTextLabel(t, label, sizeof label);
		if (op == 0x021B || op == 0x02FA || op == 0x093A) collectParams(t, 1);
		if (t.faulted) return 2;
		auto* garages = m_host ? m_host->garages() : nullptr;
		bool match = false;
		// Two stock Los Santos bays share the same IPL label.
		for (int i = 0; garages && i < garages->count; ++i) {
			auto& g = garages->entries[i];
			if (!g.named(label)) continue;
			switch (op) {
			case 0x021B:
				if (m_params[0].i <= 0 || m_host->doesCarExist(m_params[0].i))
					g.target = m_params[0].i > 0 ? m_params[0].i : 0;
				break;
			case 0x0299: g.inactive = false; break;
			case 0x02B9: g.inactive = true; break;
			case 0x02FA:
				if ((unsigned)m_params[0].i <= 45) {
					g.type = (uint8_t)m_params[0].i;
					g.target = 0;
					g.door = Garage::Auto;
				}
				break;
			case 0x0360: g.door = Garage::Open; break;
			case 0x0361: g.door = Garage::Closed; break;
			case 0x03B0: match |= g.lift == Garage::Travel; break;
			case 0x03B1: match |= g.lift == 0; break;
			case 0x093A: g.free = m_params[0].i != 0; break;
			}
		}
		if (op == 0x03B0 || op == 0x03B1) updateCompareFlag(t, match);
		return 0;
	}
	case 0x0335: // SET_FREE_RESPRAYS
	case 0x0A14: { // SET_NO_RESPRAYS
		collectParams(t, 1);
		if (t.faulted) return 2;
		auto* garages = m_host ? m_host->garages() : nullptr;
		if (garages) {
			if (op == 0x0335) garages->freeSprays = m_params[0].i != 0;
			else garages->noSprays = m_params[0].i != 0;
		}
		return 0;
	}
	case 0x0294: // SET_CAN_RESPRAY_CAR
		collectParams(t, 2);
		if (!t.faulted && m_host) m_host->setCanRespray(m_params[0].i, m_params[1].i != 0);
		return 0;
	case 0x0A30: // FIX_CAR
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_host) m_host->fixCar(m_params[0].i);
		return 0;
	case 0x0A15: // HAS_CAR_BEEN_RESPRAYED
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->takeRespray(m_params[0].i));
		return 0;
	case 0x097D: // GET_NUM_CAR_COLOURS
		collectParams(t, 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->carColourCount(m_params[0].i) : 0);
		return 0;
	case 0x0229: // CHANGE_CAR_COLOUR handle prim sec
		collectParams(t, 3);
		if (!t.faulted && m_host) m_host->changeCarColour(m_params[0].i, m_params[1].i, m_params[2].i);
		return 0;
	case 0x00C2: // IS_POINT_ON_SCREEN
	case 0x06BD: { // IS_LINE_OF_SIGHT_CLEAR
		collectParams(t,op==0x00C2 ? 4 : 11);
		if (t.faulted) return 2;
		const float a[]={m_params[0].f,m_params[1].f,m_params[2].f};
		if (op==0x00C2) updateCompareFlag(t,m_host && m_host->sight.contains(a,m_params[3].f));
		else {
			const float b[]={m_params[3].f,m_params[4].f,m_params[5].f};
			int mask=0;
			for (int i=0;i<5;++i) if (m_params[6+i].i) mask|=1<<i;
			updateCompareFlag(t,m_host && m_host->clearSight(a,b,mask));
		}
		return 0;
	}
	case 0x0364: // HAS_CHAR_SPOTTED_CHAR
	case 0x09ED: // HAS_CHAR_SPOTTED_CHAR_IN_FRONT
	case 0x0480: { // CAN_CHAR_SEE_DEAD_CHAR
		collectParams(t,2);
		if (t.faulted) return 2;
		const int actor=m_params[0].i, target=m_params[1].i;
		bool seen=false;
		if (op==0x0480) seen=m_host && m_host->seesDead(actor,target);
		else if (m_host) seen=m_host->spots(actor,target,op==0x09ED);
		updateCompareFlag(t,seen);
		return 0;
	}
	case 0x02CB: // IS_CHAR_ON_SCREEN
	case 0x02CC: // IS_OBJECT_ON_SCREEN
	case 0x04C5: // HAS_CHAR_BEEN_PHOTOGRAPHED
	case 0x0833: // HAS_OBJECT_BEEN_PHOTOGRAPHED
	case 0x0A1E: { // TAKE_PHOTO
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (op==0x0A1E) {
			takePhoto();
			if (m_host) m_host->requestPhoto(h!=0);
		} else if (op==0x04C5 || op==0x0833) updateCompareFlag(t,(m_photos & photoBit(op==0x0833,h))!=0);
		else updateCompareFlag(t,m_host && m_host->onScreen(op==0x02CC,h));
		return 0;
	}
	case 0x02CA: // IS_CAR_ON_SCREEN
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->carOnScreen(m_params[0].i));
		return 0;
	case 0x0338: // SET_CAR_VISIBLE
	case 0x0397: // SWITCH_CAR_SIREN
	case 0x0A17: { // SET_HAS_BEEN_OWNED_FOR_CAR_GENERATOR
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		const int handle = m_params[0].i;
		const bool on = m_params[1].i != 0;
		if (op == 0x0A17) m_host->setGeneratorOwned(handle, on);
		else if (op == 0x0397) m_host->switchCarSiren(handle, on);
		else m_host->setCarVisible(handle, on);
		return 0;
	}
	case 0x020A: // LOCK_CAR_DOORS
	case 0x067F: // FORCE_CAR_LIGHTS
	case 0x0919: { // SET_CAR_LIGHTS_ON
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		const int car = m_params[0].i, mode = m_params[1].i;
		if (op == 0x020A) {
			if ((unsigned)mode <= CarAccess::DamageableLock) m_host->setCarLock(car, mode);
		} else if (op == 0x067F) {
			if ((unsigned)mode <= CarLights::On) m_host->forceCarLights(car, mode);
		} else m_host->setCarLights(car, mode != 0);
		return 0;
	}
	case 0x09B3: // GET_CAR_DOOR_LOCK_STATUS
		collectParams(t, 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->carLock(m_params[0].i) : 0);
		return 0;
	case 0x0A37: // FORCE_ALL_VEHICLE_LIGHTS_OFF
		collectParams(t, 1);
		if (t.faulted) return 2;
		m_rules.vehicleBlackout = m_params[0].i != 0;
		return 0;
	case 0x020B: // EXPLODE_CAR handle
		collectParams(t, 1);
		if (m_host) m_host->explodeCar(m_params[0].i);
		return 0;
	// --- Time, Weather, World, Streaming & Entry/Exits ----------------------
	case 0x0253: // STORE_CLOCK
		if (m_host) {
			m_host->readClock(m_savedClock);
			m_clockStored = true;
		}
		return 0;
	case 0x0254: // RESTORE_CLOCK
		if (m_host && m_clockStored) m_host->restoreClock(m_savedClock);
		return 0;
	case 0x00BF: { // GET_TIME_OF_DAY -> h m
		int h = 12, m = 0;
		if (m_host) m_host->getTimeOfDay(h, m);
		m_params[0].i = h; m_params[1].i = m;
		storeParams(t, 2);
		return 0;
	}
	case 0x088E: // SET_TIME_ONE_DAY_FORWARD
		if (m_host) {
			m_host->advanceDay();
			constexpr int daysPassed = 134;
			m_host->setIntStat(daysPassed, (int32_t)((uint32_t)m_host->getIntStat(daysPassed)+1u));
		}
		return 0;
	case 0x00C1: { // CClock::GetGameClockMinutesUntil
		collectParams(t,2);
		if (t.faulted) return 2;
		int h=12, m=0;
		if (m_host) m_host->getTimeOfDay(h,m);
		const int delta=(uint8_t(m_params[0].i)-h)*60 + uint8_t(m_params[1].i)-m;
		storeGlobalOrLocalInt(delta<0 ? delta+1440 : delta);
		return 0;
	}
	case 0x00C0: // SET_TIME_OF_DAY h m
		collectParams(t, 2);
		if (m_host) m_host->setTimeOfDay(m_params[0].i, m_params[1].i);
		return 0;
	case 0x01B5: // FORCE_WEATHER w
		collectParams(t, 1);
		if (m_host) m_host->forceWeather(m_params[0].i, false);
		return 0;
	case 0x01B6: // FORCE_WEATHER_NOW w
		collectParams(t, 1);
		if (m_host) m_host->forceWeather(m_params[0].i, true);
		return 0;
	case 0x01B7: // RELEASE_WEATHER
		if (m_host) m_host->releaseWeather();
		return 0;
	case 0x04BB: // SET_AREA_VISIBLE area
		collectParams(t, 1);
		if (m_host) m_host->setArea(m_params[0].i);
		return 0;
	case 0x077E: // GET_AREA_VISIBLE -> area
		storeGlobalOrLocalInt(m_host ? m_host->getArea() : 0);
		return 0;
	case 0x0843: // GET_NAME_OF_ZONE
	case 0x08F1: { // GET_NAME_OF_INFO_ZONE
		collectParams(t,3);
		if (t.faulted) return 2;
		char name[8]{};
		if (m_host) m_host->zoneName(m_params[0].f,m_params[1].f,m_params[2].f,op==0x08F1,name);
		if (auto* dst=varPtr(t,8)) memcpy(dst,name,8);
		return 0;
	}
	case 0x08E2: { // GET_TERRITORY_UNDER_CONTROL_PERCENTAGE
		// CGangWars::UpdateTerritoryUnderControlPercentage, using live DPED strengths.
		int count=0,held=0,total=0;
		const auto* zones=m_host ? m_host->gangZones(count) : nullptr;
		for (int i=0;i<count;++i) {
			const auto* gang=zones[i].gang;
			if (zones[i].grove()) { ++held; ++total; }
			else if (gang[0]!=gang[2]) ++total;
		}
		storeGlobalOrLocalInt(total ? 100*held/total : 0);
		return 0;
	}
	case 0x09B7: // SET_ZONE_NO_COPS
	case 0x0767: // SET_ZONE_POPULATION_TYPE
	case 0x076A: case 0x076B: // SET / GET_ZONE_DEALER_STRENGTH
	case 0x076C: case 0x076D: // SET / GET_ZONE_GANG_STRENGTH
	case 0x0874: { // SET_ZONE_RACE
		char label[9];
		readTextLabel(t, label, sizeof label);
		const bool gang = op == 0x076C || op == 0x076D;
		const bool read = op == 0x076B || op == 0x076D;
		collectParams(t, (gang ? 1 : 0) + (read ? 0 : 1));
		if (t.faulted) return 2;
		auto* zone = m_host ? m_host->scriptZone(label) : nullptr;
		const int index = gang ? m_params[0].i : 0;
		if (index < 0 || index >= 10) zone = nullptr;
		if (read) {
			storeGlobalOrLocalInt(!zone ? 0 : gang ? zone->gang[index] : zone->dealer);
		} else if (zone) {
			const int value = m_params[gang ? 1 : 0].i;
			if (op == 0x0767) {
				if (value >= 0 && value < 20) zone->popType = (uint8_t)value;
			} else if (op == 0x09B7) zone->noCops = value != 0;
			else if (op == 0x0874) zone->races = value & 15;
			else {
				uint8_t& strength = gang ? zone->gang[index] : zone->dealer;
				strength = value < 0 ? 0 : value > 255 ? 255 : (uint8_t)value;
			}
		}
		return 0;
	}
	case 0x0860: // SET_CHAR_AREA_VISIBLE
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host && m_params[0].i>0 && world::validArea(m_params[1].i))
			m_host->setCharArea(m_params[0].i, m_params[1].i);
		return 0;
	case 0x09E8: // GET_CHAR_AREA_VISIBLE
		collectParams(t, 1);
		if (!t.faulted) storeGlobalOrLocalInt(m_host ? m_host->charArea(m_params[0].i) : 0);
		return 0;
	case 0x08AD: // SET_CHAR_HAS_USED_ENTRY_EXIT
		collectParams(t, 4);
		if (t.faulted) return 2;
		if (m_host && m_params[0].i > 0) m_host->useEntry(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f);
		return 0;
	case 0x094B: // GET_NAME_OF_ENTRY_EXIT_CHAR_USED
	case 0x094C: { // GET_POSITION_OF_ENTRY_EXIT_CHAR_USED
		collectParams(t, 1);
		if (t.faulted) return 2;
		char name[8]{};
		float pos[4]{};
		if (m_host && m_params[0].i > 0) m_host->usedEntry(m_params[0].i, name, pos);
		if (op == 0x094B) {
			if (auto* dst = varPtr(t, 8)) memcpy(dst, name, 8);
		} else {
			for (int i = 0; i < 4; ++i) m_params[i].f = pos[i];
			storeParams(t, 4);
		}
		return t.faulted ? 2 : 0;
	}
	case 0x08E7: // DISABLE_ALL_ENTRY_EXITS
		collectParams(t, 1);
		if (!t.faulted && m_host) m_host->disableEntries(m_params[0].i != 0);
		return 0;
	case 0x098E: { // SET_NAMED_ENTRY_EXIT_FLAG
		char name[16];
		readTextLabel(t, name, sizeof name);
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host) m_host->namedEntryFlag(name, m_params[0].i, m_params[1].i != 0);
		return 0;
	}
	case 0x09B4: // SET_CLOSEST_ENTRY_EXIT_FLAG
		collectParams(t, 5);
		if (t.faulted) return 2;
		if (m_host) m_host->closestEntryFlag(m_params[0].f, m_params[1].f,
			m_params[2].f, m_params[3].i, m_params[4].i != 0);
		return 0;
	case 0x0390: // LOAD_TEXTURE_DICTIONARY
	case 0x038F: { // LOAD_SPRITE
		if (op == 0x038F) collectParams(t, 1);
		char name[18];
		readTextLabel(t, name, sizeof name);
		if (!t.faulted && m_host) if (auto* sprites = m_host->sprites()) {
			if (op == 0x0390) sprites->dictionary(name);
			else sprites->bind(m_params[0].i, name);
		}
		return 0;
	}
	case 0x0391: // REMOVE_TEXTURE_DICTIONARY
		if (m_host) if (auto* sprites = m_host->sprites()) sprites->clear();
		return 0;
	case 0x03E3: // SET_SPRITES_DRAW_BEFORE_FADE
		collectParams(t, 1);
		if (!t.faulted && m_host) if (auto* sprites = m_host->sprites()) sprites->beforeFade = m_params[0].i != 0;
		return 0;
	case 0x03E7: // FLASH_HUD_OBJECT
	case 0x08A8: // SET_ALWAYS_DRAW_3D_MARKERS
	case 0x09A3: // DRAW_CROSSHAIR
	case 0x0A2C: { // DRAW_SUBTITLES_BEFORE_FADE
		collectParams(t,1);
		if (t.faulted) return 2;
		const int value=m_params[0].i;
		if (op==0x03E7) m_visibility.flash(value);
		else if (op==0x08A8) m_visibility.distantMarkers=value!=0;
		else if (op==0x09A3) m_visibility.crosshair=value!=0;
		else m_visibility.subtitlesBeforeFade=value!=0;
		return 0;
	}
	case 0x0A40: { // CREATE_USER_3D_MARKER
		collectParams(t,4);
		if (t.faulted) return 2;
		const int h=userMarkers.add(m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].i,
		                            m_host ? m_host->objectArea() : 0);
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x0A41: // REMOVE_USER_3D_MARKER
		collectParams(t,1);
		if (t.faulted) return 2;
		userMarkers.remove(m_params[0].i);
		return 0;
	case 0x074B: // DRAW_SPRITE_WITH_ROTATION
	case 0x038D: // DRAW_SPRITE
	case 0x038E: { // DRAW_RECT
		const int offset = op != 0x038E;
		const int rotated = op == 0x074B;
		collectParams(t, 8 + offset + rotated);
		if (!t.faulted && m_host) if (auto* sprites = m_host->sprites()) {
			const Param* p = m_params + offset;
			const Param* c = p + 4 + rotated;
			const int slot = offset ? m_params[0].i : 0;
			sprites->push(offset && !slot ? -1 : slot, p[0].f, p[1].f, p[2].f, p[3].f,
			              {byte(c[0].i), byte(c[1].i), byte(c[2].i), byte(c[3].i)}, rotated ? p[4].f : 0);
		}
		return 0;
	}
	case 0x07FB: { // SWITCH_ENTRY_EXIT "name" enable
		char nm[16];
		readTextLabel(t, nm, sizeof nm);
		collectParams(t, 1);
		if (m_host) m_host->switchEntryExit(nm, m_params[0].i != 0);
		return 0;
	}
	case 0x09CC: { // DOES_OBJECT_HAVE_THIS_MODEL
		collectParams(t, 2);
		if (t.faulted) return 2;
		const auto* object = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		updateCompareFlag(t, object && object->model == m_params[1].i);
		return 0;
	}
	case 0x09B2: { // GET_RANDOM_CAR_MODEL_IN_MEMORY
		collectParams(t, 1);
		if (t.faulted) return 2;
		LoadedCarChoices choices(m_params[0].i != 0);
		if (m_host) m_host->loadedCars(choices);
		int carClass;
		const int model = choices.pick(m_rules.traffic, [this] { return nextRand(); }, carClass);
		storeGlobalOrLocalInt(model);
		storeGlobalOrLocalInt(carClass);
		return 0;
	}
	case 0x07DE: // IS_MODEL_IN_CDIMAGE
	case 0x0488: // IS_MODEL_AVAILABLE
	case 0x081E: // IS_THIS_MODEL_A_BOAT
	case 0x081F: // IS_THIS_MODEL_A_PLANE
	case 0x0820: // IS_THIS_MODEL_A_HELI
	case 0x0A01: { // IS_THIS_MODEL_A_CAR
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int model = m_params[0].i;
		bool match = false;
		if (op == 0x07DE) match = m_host && m_host->modelInArchive(model);
		else if (op == 0x0488) match = m_host && m_host->modelDefined(model);
		else if (m_host && model > 0) {
			// CModelInfo::Is*Model uses the exact IDE subtype, even when
			// another subtype shares the same DS physics implementation.
			const auto expected = op == 0x081E ? vehdata::VEH_BOAT :
			                      op == 0x081F ? vehdata::VEH_PLANE :
			                      op == 0x0820 ? vehdata::VEH_HELI : vehdata::VEH_CAR;
			match = m_host->vehicleType(model) == expected;
		}
		updateCompareFlag(t, match);
		return 0;
	}
	case 0x0247: // REQUEST_MODEL modelId
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_host) requestModel(t,m_host->modelRequestKey(m_params[0].i));
		return 0;
	case 0x0248: // HAS_MODEL_LOADED modelId
		collectParams(t, 1);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && (t.mapScript==Thread::FoodVendor ?
			m_host->prepareVendor(m_params[0].i) : m_host->hasModelLoaded(m_params[0].i)));
		return 0;
	case 0x0249: // MARK_MODEL_AS_NO_LONGER_NEEDED modelId
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (m_host) m_params[0].i = m_host->modelRequestKey(m_params[0].i);
		releaseModels(t,&m_params[0].i);
		return 0;
	case 0x038B: // LOAD_ALL_MODELS_NOW
		for (const auto& request : m_models) if (request.owners && !request.ready) {
			t.ip = opIp;
			return 1; // yield only the caller while normal streaming advances
		}
		return 0;
	case 0x04E4: // REQUEST_COLLISION x y
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[0].f) && isfinite(m_params[1].f))
			m_host->requestCollision(m_params[0].f, m_params[1].f);
		return 0;
	case 0x03CB: // LOAD_SCENE x y z
	case 0x0A0B: { // LOAD_SCENE_IN_DIRECTION
		const int n = op == 0x03CB ? 3 : 4;
		collectParams(t, n);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		for (int i=0; i<n; ++i) if (!isfinite(m_params[i].f)) return 0;
		// Serialize destination scans. Only the issuing thread waits for its ticket.
		if (m_host->loadingScene()) { t.ip = opIp; return 1; }
		if (n == 3) m_host->loadScene(m_params[0].f, m_params[1].f, m_params[2].f);
		else m_host->loadSceneInDirection(m_params[0].f, m_params[1].f, m_params[2].f, m_params[3].f);
		t.sceneTicket = m_host->loadingScene();
		return t.sceneTicket ? 1 : 0;
	}
	case 0x046D: { // GET_NUMBER_OF_FOLLOWERS
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		int n=0;
		if (h>0 && m_host && m_host->doesCharExist(h) && !m_host->isCharDead(h)) {
			for (const auto& group : m_groups.entries) {
				if (!group.used || group.leader!=h) continue;
				for (int member : group.members)
					if (member>0 && m_host->doesCharExist(member) && !m_host->isCharDead(member)) ++n;
			}
		}
		storeGlobalOrLocalInt(n);
		return 0;
	}
	case 0x062F: // CREATE_GROUP
		collectParams(t, 1);
		if (t.faulted) return 2;
		{
			const int h = m_groups.create();
			if (auto* g = m_groups.find(h)) g->allocator = m_params[0].i;
			storeGlobalOrLocalInt(h);
		}
		return 0;
	case 0x07B3: // SET_GROUP_DEFAULT_TASK_ALLOCATOR
		collectParams(t,2);
		if (t.faulted) return 2;
		if (auto* g = m_groups.find(m_params[0].i)) g->allocator = m_params[1].i;
		return 0;
	case 0x07AF: // GET_PLAYER_GROUP
		collectParams(t, 1);
		storeGlobalOrLocalInt((unsigned)m_params[0].i <= 1 ? 0 : -1);
		return 0;
	case 0x08F5: // MAKE_PLAYER_GANG_DISAPPEAR
	case 0x08F6: // MAKE_PLAYER_GANG_REAPPEAR
		if (m_host) m_host->hideGang(op == 0x08F5);
		return 0;
	case 0x06F0: { // SET_GROUP_SEPARATION_RANGE
		collectParams(t, 2);
		auto* group = m_groups.find(m_params[0].i);
		const float range = m_params[1].f;
		if (!t.faulted && group) group->separation = range > 0 ? range : 0;
		return 0;
	}
	case 0x087F: // SET_CHAR_NEVER_LEAVES_GROUP
		collectParams(t, 2);
		if (!t.faulted && m_host && m_params[0].i > 1)
			m_host->setCharRules(m_params[0].i, EntityRules::NeverLeave,
			                     m_params[1].i ? EntityRules::NeverLeave : 0);
		return 0;
	case 0x0956: // FIND_MAX_NUMBER_OF_GROUP_MEMBERS
		storeGlobalOrLocalInt(m_groups.recruitLimit(m_host ? m_host->totalRespect() : 0));
		return 0;
	case 0x09DD: { // MAKE_ROOM_IN_PLAYER_GANG_FOR_MISSION_PEDS
		collectParams(t, 1);
		if (t.faulted || !m_host || m_params[0].i <= 0) return 0;
		auto& group = m_groups.entries[0];
		int free = Groups::Capacity - group.size();
		for (int i = Groups::Capacity - 1; i >= 0 && free < m_params[0].i; --i) {
			const int actor = group.members[i];
			if (!actor || !m_host->canDismiss(actor)) continue;
			m_groups.detach(actor);
			m_host->releaseChar(actor);
			++free;
		}
		return 0;
	}
	case 0x0864: // ENABLE_ENTRY_EXIT_PLAYER_GROUP_WARPING
		collectParams(t, 4);
		if (t.faulted) return 2;
		if (m_host) m_host->setGroupWarp(m_params[0].f, m_params[1].f,
		                                             m_params[2].f, m_params[3].i != 0);
		return 0;
	case 0x0940: { // SET_GROUP_FOLLOW_STATUS
		collectParams(t, 2);
		auto* group = m_groups.find(m_params[0].i);
		if (!t.faulted && group) group->noBoarding = !m_params[1].i;
		return 0;
	}
	case 0x0A20: // SET_PLAYER_GROUP_TO_FOLLOW_ALWAYS
	case 0x0A31: // SET_PLAYER_GROUP_TO_FOLLOW_NEVER
		collectParams(t, 2);
		if (!t.faulted && (unsigned)m_params[0].i <= 1)
			m_groups.force(op == 0x0A20 ? Groups::Always : Groups::Never, m_params[1].i != 0);
		return 0;
	case 0x07CB: // LISTEN_TO_PLAYER_GROUP_COMMANDS
		collectParams(t, 2);
		if (!t.faulted && m_host && m_params[0].i > 1)
			m_host->setCharRules(m_params[0].i, EntityRules::IgnoreOrders,
			                     m_params[1].i ? 0 : EntityRules::IgnoreOrders);
		return 0;
	case 0x07B4: // SET_PLAYER_GROUP_RECRUITMENT
		collectParams(t, 2);
		if (!t.faulted && (unsigned)m_params[0].i <= 1) m_groups.recruitment = m_params[1].i != 0;
		return 0;
	case 0x08F4: { // SET_SCRIPT_LIMIT_TO_GANG_SIZE
		collectParams(t, 1);
		const int n = m_params[0].i;
		if (!t.faulted) m_groups.limit = n < 0 ? 0 : n > Groups::Capacity ? Groups::Capacity : n;
		return 0;
	}
	case 0x0630: // SET_GROUP_LEADER
	case 0x0631: // SET_GROUP_MEMBER
		collectParams(t, 2);
		if (!t.faulted && m_host && m_host->doesCharExist(m_params[1].i))
			m_groups.assign(m_params[0].i, m_params[1].i, op == 0x0630);
		return 0;
	case 0x0632: { // REMOVE_GROUP
		collectParams(t, 1);
		auto* group = m_groups.find(m_params[0].i);
		if (!t.faulted && group && m_params[0].i) *group = {};
		return 0;
	}
	case 0x06C9: // REMOVE_CHAR_FROM_GROUP
		collectParams(t, 1);
		if (!t.faulted) m_groups.detach(m_params[0].i);
		return 0;
	case 0x06EE: // IS_GROUP_MEMBER
	case 0x06EF: { // IS_GROUP_LEADER
		collectParams(t, 2);
		const auto* g = m_groups.find(m_params[1].i);
		const int actor = m_params[0].i;
		updateCompareFlag(t, g && actor > 0 && (op == 0x06EF ? g->leader == actor : g->slot(actor) >= 0));
		return 0;
	}
	case 0x07FD: // DOES_GROUP_EXIST
		collectParams(t, 1);
		updateCompareFlag(t, m_groups.find(m_params[0].i) != nullptr);
		return 0;
	case 0x07F6: { // GET_GROUP_SIZE
		collectParams(t, 1);
		const auto* g = m_groups.find(m_params[0].i);
		m_params[0].i = g && g->leader;
		m_params[1].i = g ? g->size() : 0;
		storeParams(t, 2);
		return 0;
	}
	case 0x092B: { // GET_GROUP_MEMBER
		collectParams(t, 2);
		const auto* g = m_groups.find(m_params[0].i);
		const unsigned slot = m_params[1].i;
		const int actor = g && slot < Groups::Capacity ? g->members[slot] : 0;
		storeGlobalOrLocalInt(actor ? actor : -1);
		return 0;
	}
	case 0x0746: // SET_RELATIONSHIP
	case 0x0747: // CLEAR_RELATIONSHIP
	case 0x07E8: { // IS_RELATIONSHIP_SET
		collectParams(t, 3);
		if (t.faulted) return 2;
		const int value = m_params[0].i, from = m_params[1].i, to = m_params[2].i;
		if (op == 0x07E8)
			updateCompareFlag(t, (unsigned)value <= Attitudes::Hate && m_relationships.get(from, to) == value);
		else m_relationships.change(from, to, value, op == 0x0747);
		return 0;
	}
	case 0x077A: // SET_CHAR_RELATIONSHIP
	case 0x077B: // CLEAR_CHAR_RELATIONSHIP
	case 0x077C: { // CLEAR_ALL_CHAR_RELATIONSHIPS
		collectParams(t, op == 0x077C ? 2 : 3);
		const int to = op == 0x077C ? -1 : m_params[2].i;
		if (!t.faulted && m_host && (unsigned)m_params[1].i <= Attitudes::Hate &&
		    (op == 0x077C || (unsigned)to < 32))
			m_host->changeAttitude(m_params[0].i, m_params[1].i, to, op != 0x077A);
		return 0;
	}
	case 0x023D: // HAS_SPECIAL_CHARACTER_LOADED
		collectParams(t, 1);
		updateCompareFlag(t, !t.faulted && m_host && m_host->specialLoaded(m_params[0].i));
		return 0;
	case 0x0296: // UNLOAD_SPECIAL_CHARACTER
		collectParams(t, 1);
		if (!t.faulted && m_host) m_host->unloadSpecialCharacter(m_params[0].i);
		return 0;
	case 0x0245: { // SET_ANIM_GROUP_FOR_CHAR
		collectParams(t, 1);
		char group[17];
		readTextLabel(t, group, sizeof group);
		if (!t.faulted && m_host) m_host->setAnimGroup(m_params[0].i, group);
		return 0;
	}
	case 0x051E: // GET_RADIO_CHANNEL
		storeGlobalOrLocalInt(m_host ? m_host->radioChannel() : 12);
		return 0;
	case 0x0A26: // SET_RADIO_TO_PLAYERS_FAVOURITE_STATION
		if (m_host && m_host->isPlayerInAnyCar()) {
			const int station=m_host->getIntStat(326);
			if (unsigned(station)<11) m_host->setRadioChannel(station);
		}
		return 0;
	case 0x0917: { // SWITCH_AUDIO_ZONE
		char name[17];
		readTextLabel(t,name,sizeof name);
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host && name[0]) m_host->switchAudioZone(name,m_params[0].i!=0);
		return 0;
	}
	case 0x0855: // GET_SOUND_LEVEL_AT_COORDS
		collectParams(t,4);
		if (t.faulted) return 2;
		storeGlobalOrLocalFloat(m_host ? m_host->soundLevel(m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f) : 0);
		return 0;
	case 0x041E: // SET_RADIO_CHANNEL
		collectParams(t, 1);
		if (!t.faulted && m_host) m_host->setRadioChannel(m_params[0].i);
		return 0;
	case 0x07A1: { // SET_NEXT_DESIRED_MOVE_STATE
		collectParams(t, 1);
		const int mode = m_params[0].i;
		t.nextMove = mode >= 4 && mode <= 7 ? mode : 0;
		return 0;
	}
	case 0x07E0: // SET_BLIP_AS_FRIENDLY
		collectParams(t, 2);
		if (!t.faulted && m_host) m_host->setFriendlyBlip(m_params[0].i, m_params[1].i != 0);
		return 0;
	case 0x0852: // SET_CAR_CAN_BE_VISIBLY_DAMAGED
		collectParams(t, 2);
		if (!t.faulted && m_host) m_host->setCarRules(m_params[0].i, EntityRules::HideDamage,
			m_params[1].i ? 0 : EntityRules::HideDamage);
		return 0;
	case 0x08AF: // SET_CHAR_MAX_HEALTH
		collectParams(t, 2);
		if (!t.faulted && m_host) m_host->setMaxHealth(m_params[0].i, m_params[1].i);
		return 0;
	case 0x09D2: // ENABLE_AMBIENT_CRIME
		collectParams(t, 1);
		if (!t.faulted) m_rules.ambientCrime = m_params[0].i != 0;
		return 0;
	case 0x023C: { // LOAD_SPECIAL_CHARACTER slot name
		collectParams(t, 1);
		const int slot = m_params[0].i;
		char name[9] = {};
		readTextLabel(t, name, sizeof name);
		if (!t.faulted && m_host) m_host->loadSpecialCharacter(slot, name);
		return 0;
	}
	case 0x0503: { // CREATE_SWAT_ROPE
		collectParams(t,5);
		if (t.faulted) return 2;
		const float x=m_params[2].f,y=m_params[3].f,z=m_params[4].f;
		int h=0;
		if (m_host && isfinite(x) && isfinite(y) && isfinite(z)) {
			for (auto& d:descents) if (!d.actor) {
				h=m_host->createChar(m_params[0].i,m_params[1].i,x,y,z);
				if (h>0) {
					d={h,m_host->charArea(h),x,y,z,z};
					m_host->freezeChar(h,true);
				}
				break;
			}
		}
		storeGlobalOrLocalInt(h);
		return t.faulted ? 2 : 0;
	}
	case 0x009A: { // CREATE_CHAR pedType modelId x y z -> handle
		collectParams(t, 5);
		int h=0;
		if (t.mapScript==Thread::FoodVendor) {
			h=m_host->createVendor(m_params[0].i,m_params[1].i,m_params[2].f,m_params[3].f,m_params[4].f);
			if (!h) { t.active=false; return 2; }
		} else if (m_host) h=m_host->createChar(m_params[0].i,m_params[1].i,m_params[2].f,m_params[3].f,m_params[4].f);
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x009B: // DELETE_CHAR handle
		collectParams(t, 1);
		cancelRun(m_params[0].i);
		m_groups.detach(m_params[0].i);
		if (m_host) m_host->deleteChar(m_params[0].i);
		return 0;
	case 0x01C2: // MARK_CHAR_AS_NO_LONGER_NEEDED handle
		collectParams(t, 1);
		// A map cart owns its seller exclusively. Let finishBrain remove it
		// instead of releasing it into the population on every return visit.
		if (t.mapScript==Thread::FoodVendor && m_params[0].i==t.locals[2].i) return 0;
		cancelRun(m_params[0].i);
		m_groups.detach(m_params[0].i);
		if (m_host) m_host->releaseChar(m_params[0].i);
		return 0;
	case 0x056E: // DOES_VEHICLE_EXIST handle
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->doesCarExist(m_params[0].i));
		return 0;
	case 0x02E3: // GET_CAR_SPEED handle -> spd
		collectParams(t, 1);
		storeGlobalOrLocalFloat(m_host ? m_host->getCarSpeed(m_params[0].i) : 0.0f);
		return 0;
	case 0x02A0: // IS_CHAR_STOPPED
	case 0x01C1: // IS_CAR_STOPPED
		collectParams(t, 1);
		updateCompareFlag(t, !t.faulted && m_host && (op == 0x01C1 ? m_host->carStopped(m_params[0].i)
		                                                         : m_host->charStopped(m_params[0].i)));
		return 0;
	case 0x031D: // HAS_CHAR_BEEN_DAMAGED_BY_WEAPON
	case 0x031E: // HAS_CAR_BEEN_DAMAGED_BY_WEAPON
		collectParams(t, 2);
		if (t.faulted) return 2;
		updateCompareFlag(t, damage.matchesCause(op == 0x031D ? Parent::Char : Parent::Car,
		                                         m_params[0].i, m_params[1].i));
		return 0;
	case 0x0467: // CLEAR_CHAR_LAST_WEAPON_DAMAGE
	case 0x0468: // CLEAR_CAR_LAST_WEAPON_DAMAGE
		collectParams(t, 1);
		if (t.faulted) return 2;
		damage.setCause(op == 0x0467 ? Parent::Char : Parent::Car, m_params[0].i, UnknownDamage);
		return 0;
	case 0x051A: // HAS_CHAR_BEEN_DAMAGED_BY_CHAR
	case 0x051B: // HAS_CHAR_BEEN_DAMAGED_BY_CAR
	case 0x051C: // HAS_CAR_BEEN_DAMAGED_BY_CHAR
	case 0x051D: { // HAS_CAR_BEEN_DAMAGED_BY_CAR
		collectParams(t, 2);
		if (t.faulted) return 2;
		const auto victim = op < 0x051C ? Parent::Char : Parent::Car;
		const auto attacker = (op & 1) ? Parent::Car : Parent::Char;
		// HasCharBeenDamagedByChar also accepts the actor's current vehicle.
		updateCompareFlag(t, op == 0x051A ? damage.byChar(m_params[0].i,m_params[1].i,m_host)
		                                  : op == 0x051D ? damage.byCar(m_params[0].i,m_params[1].i,m_host)
		                                  : damage.matches(victim,m_params[0].i,attacker,m_params[1].i));
		return 0;
	}
	case 0x054E: // CLEAR_CHAR_LAST_DAMAGE_ENTITY
	case 0x054F: // CLEAR_CAR_LAST_DAMAGE_ENTITY
		collectParams(t, 1);
		if (t.faulted) return 2;
		damage.record(op == 0x054E ? Parent::Char : Parent::Car, m_params[0].i, Parent::None, 0);
		return 0;
	case 0x0547: // IS_CHAR_TOUCHING_VEHICLE
		collectParams(t, 2);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->charTouchingCar(m_params[0].i, m_params[1].i));
		return 0;
	case 0x03CC: // ADD_STUCK_CAR_CHECK
	case 0x072F: { // ADD_STUCK_CAR_CHECK_WITH_WARP
		collectParams(t, op == 0x072F ? 7 : 3);
		if (t.faulted) return 2;
		const int car = m_params[0].i;
		auto* c = carCheck(car);
		if (!c || !m_host || m_host->isCarDead(car)) return 0;
		uint8_t flags = 0;
		if (op == 0x072F) {
			if (m_params[3].i) flags |= CarCheck::Stuck;
			if (m_params[4].i) flags |= CarCheck::Flipped;
			if (m_params[5].i) flags |= CarCheck::Water;
		}
		c->watch(*m_host, car, m_params[1].f, m_params[2].i, flags, flags ? m_params[6].i : 0);
		return 0;
	}
	case 0x018F: // IS_CAR_STUCK_ON_ROOF
	case 0x0190: // ADD_UPSIDEDOWN_CAR_CHECK
	case 0x0191: // REMOVE_UPSIDEDOWN_CAR_CHECK
	case 0x03CD: // REMOVE_STUCK_CAR_CHECK
	case 0x03CE: // IS_CAR_STUCK
	case 0x06FC: // DOES_CAR_HAVE_STUCK_CAR_CHECK
	case 0x02BF: { // IS_CAR_IN_WATER
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int car = m_params[0].i;
		auto* c = carCheck(car);
		if (op == 0x0190 || op == 0x0191) {
			if (c) {
				c->roofEnabled = op == 0x0190 && m_host && !m_host->isCarDead(car);
				c->roofMs = 0;
			}
		} else if (op == 0x03CD) {
			if (c) c->removeStuck();
		} else if (op == 0x02BF) updateCompareFlag(t, m_host && m_host->carInWater(car));
		else updateCompareFlag(t, c && (op == 0x018F ? c->roofEnabled && c->onRoof() :
		                                op == 0x06FC ? c->limit != 0 : c->stuck()));
		return 0;
	}
	case 0x01F4: // IS_CAR_UPSIDEDOWN handle
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->isCarUpsideDown(m_params[0].i));
		return 0;
	case 0x0918: // SET_CAR_ENGINE_ON handle on
		collectParams(t, 2);
		if (m_host) m_host->setCarEngineOn(m_params[0].i, m_params[1].i != 0);
		return 0;

	// --- Objects, Pickups, Spheres, Stats & World Queries -------------------
	case 0x035C: { // PLACE_OBJECT_RELATIVE_TO_CAR
		collectParams(t, 5);
		if (t.faulted) return 2;
		auto* o = currentObject(m_params[0].i);
		ObjectPose car;
		if (!o || !m_host->carPose(m_params[1].i, car)) return 0;
		const float x = m_params[2].f, y = m_params[3].f, z = m_params[4].f;
		if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
		for (int i=0; i<3; ++i)
			o->pos[i] = car.pos[i] + car.basis[0][i]*x + car.basis[1][i]*y + car.basis[2][i]*z;
		o->dirty = true;
		return 0;
	}
	case 0x050E: { // SORT_OUT_OBJECT_COLLISION_WITH_CAR
		collectParams(t, 2);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		const int car = m_params[1].i;
		if (o && (car == 0 || m_host->doesCarExist(car))) o->ignoredCar = car;
		return 0;
	}
	case 0x0723: { // BREAK_OBJECT
		collectParams(t, 2);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (o && o->health) {
			if (particles::enabled && (o->area==13 || o->area==m_host->objectArea()))
				effects.fragments(o->pos,m_host->objectArea(),m_params[1].i);
			o->setHealth(0);
			o->dirty = true;
			o->dynamic = false;
			o->anim = {};
			m_host->releaseObjectClip(m_params[0].i);
		}
		return 0;
	}
	case 0x07C3: { // GET_OBJECT_QUATERNION
		collectParams(t, 1);
		float q[4] = {0,0,0,1};
		if (const auto* o = currentObject(m_params[0].i)) o->quaternion(q);
		for (float v : q) storeGlobalOrLocalFloat(v);
		return 0;
	}
	case 0x07C4: { // SET_OBJECT_QUATERNION
		collectParams(t, 5);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (o && o->setQuaternion(m_params[1].f, m_params[2].f, m_params[3].f, m_params[4].f))
			o->dirty = true;
		return 0;
	}
	case 0x08D2: // SET_OBJECT_SCALE
	case 0x0906: // SET_OBJECT_MASS
	case 0x0908: { // SET_OBJECT_TURN_MASS
		collectParams(t, 2);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		const float value = m_params[1].f;
		if (!o || !isfinite(value) || value <= 0) return 0;
		if (op == 0x0906) o->mass = value;
		else if (op == 0x0908) o->turnMass = value;
		else {
			o->scale = fminf(value, 32767.f / 4096.f);
			o->dirty = true;
		}
		return 0;
	}
	case 0x0907: // GET_OBJECT_MASS
	case 0x0909: { // GET_OBJECT_TURN_MASS
		collectParams(t, 1);
		const auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		storeGlobalOrLocalFloat(o ? (op == 0x0907 ? o->mass : o->turnMass) : 0.f);
		return 0;
	}
	case 0x075A: // PLAY_OBJECT_ANIM
	case 0x0836: // SET_OBJECT_ANIM_SPEED
	case 0x0837: // IS_OBJECT_PLAYING_ANIM
	case 0x0839: // GET_OBJECT_ANIM_CURRENT_TIME
	case 0x083A: { // SET_OBJECT_ANIM_CURRENT_TIME
		collectParams(t, 1);
		const int h = m_params[0].i;
		char name[32], block[32];
		readTextLabel(t, name, sizeof name);
		if (op == 0x075A) {
			readTextLabel(t, block, sizeof block);
			collectParams(t, 3);
		} else if (op == 0x0836 || op == 0x083A) collectParams(t, 1);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(h) : nullptr;
		const uint32_t hash = sa_hash::fnv1a(name);
		const bool match = o && o->anim.end && o->anim.hash == hash;
		if (op == 0x0837) updateCompareFlag(t, match);
		else if (op == 0x0839) storeGlobalOrLocalFloat(match ? float(o->anim.time)/o->anim.end : 0.f);
		else if (op == 0x075A && o) {
			const int length = m_host->bindObjectClip(h, name, block);
			if (length > 0) {
				o->anim = {hash, 0, length*1000, 1.f, m_params[1].i != 0, m_params[2].i != 0};
				o->dirty = true;
			}
		} else if (match && isfinite(m_params[0].f)) {
			if (op == 0x0836) o->anim.speed = fmaxf(-16, fminf(16, m_params[0].f));
			else {
				o->anim.time = int(fmaxf(0, fminf(1, m_params[0].f)) * o->anim.end);
				o->dirty = true;
			}
		}
		return 0;
	}
	case 0x0107: // CREATE_OBJECT model x y z -> handle
	case 0x029B: { // CREATE_OBJECT_NO_OFFSET model x y z -> handle
		collectParams(t, 4);
		if (t.faulted) return 2;
		const int h = m_host ? m_host->createObject(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f) : 0;
		if (h) {
			entityRemoved(Parent::Object, h); // A released slot can be reused without DELETE_OBJECT.
			auto& object = *m_host->objects.get(h);
			// CRunningScript::CreateObject places the model base at the given
			// height. CREATE_OBJECT_NO_OFFSET uses the model origin instead.
			if (op==0x0107) {
				float bounds[6]{};
				m_host->objectBounds(object,bounds);
				auto& pos=object.pos;
				if (pos[2] <= -100.f) {
					// The DS ground probe only spans the area near the player.
					float x, y, z;
					m_host->getPlayerPos(x, y, z);
					pos[2] = m_host->getGroundZ(pos[0], pos[1], z + 1.f);
				}
				pos[2]-=bounds[2];
				object.spawn[2]=pos[2];
			}
			object.mission = t.isMission;
			const uint32_t index = 0u - uint32_t(object.model);
			if (index < sizeof objectMassIndex && m_hdr.numUsedObjects == sizeof objectMassIndex &&
			    m_hdr.seg1UsedObjects == objectMassSegment) {
				const auto& pair = objectMasses[objectMassIndex[index]];
				object.mass = pair[0];
				object.turnMass = pair[1];
			}
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x08E9: // SET_OBJECT_AS_STEALABLE
		collectParams(t,2);
		if (t.faulted) return 2;
		if (auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr)
			o->stealable = m_params[1].i != 0;
		return 0;
	case 0x0866: // GET_CLOSEST_STEALABLE_OBJECT
		collectParams(t,4);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->objects.stealableNear(m_params[0].f,m_params[1].f,
			m_params[2].f,m_params[3].f,m_host->objectArea()) : -1);
		return 0;
	case 0x09A2: // REMOVE_OBJECT_ELEGANTLY
		collectParams(t,1);
		if (t.faulted) return 2;
		if (auto* o = currentObject(m_params[0].i); o && !o->removal) {
			o->removal = Object::RemovalMs;
			m_host->setObjectCollision(m_params[0].i,false);
			o->stealable = false;
			o->dirty = true;
		}
		return 0;
	case 0x0179: case 0x023B: case 0x0897: { // character or car touching a prop
		collectParams(t,2);
		if (t.faulted) return 2;
		const auto* o = currentObject(m_params[1].i);
		const int h = m_params[0].i;
		bool hit = false;
		const int object=m_params[1].i;
		if (o && h>0) {
			if (op == 0x0897) hit = m_host->touchesObject(Parent::Car,h,*o,object);
			else if (m_host->doesCharExist(h)) {
				const auto* policy=h==1 ? &m_rules.playerCombat : m_host->actorCombat(h);
				if (!m_host->charInAnyCar(h)) {
					if (!policy || (!policy->noCollision && policy->ignoredObject!=object))
						hit = m_host->touchesObject(Parent::Char,h,*o,object);
				} else if (op == 0x0179) {
					const int car=h==1 ? m_host->getPlayerCarHandle() : m_host->passengerCar(h);
					hit = m_host->touchesObject(Parent::Car,car,*o,object);
				}
			}
		}
		updateCompareFlag(t,hit);
		return 0;
	}
	case 0x04E7: // IS_OBJECT_IN_WATER
	case 0x05A3: // IS_OBJECT_STATIC
	case 0x0984: // GET_OBJECT_MODEL
	case 0x059F: // GET_OBJECT_VELOCITY
	case 0x05A6: // GET_OBJECT_ROTATION_VELOCITY
	case 0x05A8: { // GET_OBJECT_SPEED
		collectParams(t,1);
		if (t.faulted) return 2;
		const auto* o = currentObject(m_params[0].i);
		if (op == 0x04E7) updateCompareFlag(t,o && m_host->objectInWater(*o));
		else if (op == 0x05A3) updateCompareFlag(t,o && o->parent == Parent::None && (!o->dynamic || o->frozen));
		else if (op == 0x0984) storeGlobalOrLocalInt(o ? o->model : -1);
		else if (op == 0x05A8) {
			float speed2 = 0;
			if (o) for (float v : o->velocity) speed2 += v*v;
			storeGlobalOrLocalFloat(sqrtf(speed2));
		} else {
			for (int i=0; i<3; ++i) m_params[i].f = o ? (op == 0x059F ? o->velocity[i] : o->angular[i]) : 0;
			storeParams(t,3);
		}
		return 0;
	}
	case 0x05A1: case 0x05A2: { // ADD_TO / SET_OBJECT_ROTATION_VELOCITY
		collectParams(t,4);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (o) o->setMotion(true,op==0x05A1,m_params[1].f,m_params[2].f,m_params[3].f);
		return 0;
	}
	case 0x034D: // ROTATE_OBJECT
	case 0x034E: { // SLIDE_OBJECT
		const bool rotate = op == 0x034D;
		collectParams(t, rotate ? 4 : 8);
		const int h = m_params[0].i;
		auto* o = m_host ? m_host->objects.get(h) : nullptr;
		bool done = false, changed = false;
		if (o && o->health && !o->locked && o->parent == Parent::None) {
			ObjectPose next = *o;
			done = true;
			if (rotate) {
				const float target = m_params[1].f;
				const float delta = remainderf(target - o->heading, 360.f);
				const float step = fabsf(m_params[2].f) * m_objectStep;
				done = fabsf(delta) <= step;
				changed = delta != 0 && step > 0;
				if (changed) {
					float angle = fmodf(done ? target : o->heading + copysignf(step, delta), 360.f);
					if (angle < 0) angle += 360;
					next.rotate(0, 0, angle);
				}
			} else {
				for (int i = 0; i < 3; ++i) {
					const float delta = m_params[i+1].f - o->pos[i];
					const float step = fabsf(m_params[i+4].f) * m_objectStep;
					if (fabsf(delta) <= step) next.pos[i] = m_params[i+1].f;
					else { next.pos[i] += copysignf(step, delta); done = false; }
					changed |= next.pos[i] != o->pos[i];
				}
			}
			if (changed && o->collision && m_params[rotate ? 3 : 7].i && m_host->objectBlocked(h, next)) {
				o->impact(0);
				done = false;
			} else if (changed) {
				static_cast<ObjectPose&>(*o) = next;
				o->dirty = true;
			}
		}
		updateCompareFlag(t, done);
		return 0;
	}
	case 0x079D: case 0x079E: case 0x07F9: case 0x07FA: // PLAYER_ENTERED_*_CRANE
	case 0x079F: // PLAYER_LEFT_CRANE
		if (m_host) m_host->enterCrane(op);
		return 0;
	case 0x0898: // ENABLE_CRANE_CONTROLS
		collectParams(t,3);
		if (t.faulted) return 2;
		if (m_host) m_host->craneControls = (m_params[0].i ? 1 : 0) |
			(m_params[1].i ? 2 : 0) | (m_params[2].i ? 4 : 0);
		return 0;
	case 0x08A5: case 0x0916: // WINCH_CAN_PICK_*_UP
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) m_host->setLiftable(op==0x08A5 ? Parent::Car : Parent::Object,m_params[0].i,m_params[1].i!=0);
		return 0;
	case 0x0788: case 0x0789: case 0x078B: // helicopter magnet
	case 0x0796: case 0x0797: case 0x0798: case 0x0799: { // object rope
		collectParams(t,op==0x0788 || op==0x0797 ? 2 : 1);
		if (t.faulted) return 2;
		const bool heli = op <= 0x078B;
		const bool create = (op==0x0788 && m_params[1].i) || (op==0x0797 && isfinite(m_params[1].f));
		auto* r = m_host ? m_host->hoist(heli ? Parent::Car : Parent::Object,m_params[0].i,create) : nullptr;
		if (r && create && heli) r->manual=false;
		if (op==0x078B || op==0x0798) {
			const bool held = r && m_host->hasLoad(*r);
			// The two commands swap the character and vehicle outputs.
			m_params[heli ? 0 : 1].i = held && r->load==Parent::Char ? r->handle : -1;
			m_params[heli ? 1 : 0].i = held && r->load == Parent::Car ? r->handle : -1;
			m_params[2].i = held && r->load == Parent::Object ? r->handle : -1;
			storeParams(t,3);
		} else if (op==0x0796) storeGlobalOrLocalFloat(r ? r->length : 0);
		else if (r && op==0x0797) {
			if (create) {
				r->length=fmaxf(0,fminf(64,m_params[1].f));
				r->advance(1);
				m_host->updateAttachments();
			}
		} else if (r && !create) {
			m_host->drop(*r);
			if (op==0x0788) *r = {};
		}
		return t.faulted ? 2 : 0;
	}
	case 0x0686: // IS_VEHICLE_ATTACHED
	case 0x01F3: { // IS_CAR_IN_AIR_PROPER
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		updateCompareFlag(t,m_host && (op==0x01F3 ? m_host->carAirborne(h) :
		                  h>0 && h<=MAX_SCRIPT_CARS && (m_host->linked & (entity_limits::vehicleBit(h-1)))));
		return 0;
	}
	case 0x0858: // SET_HEADING_FOR_ATTACHED_PLAYER
	case 0x0861: { // IS_ATTACHED_PLAYER_HEADING_ACHIEVED
		collectParams(t,op==0x0858 ? 3 : 1);
		if (t.faulted) return 2;
		auto* m=m_host && m_params[0].u<=1 ? m_host->mountFor(1) : nullptr;
		if (op==0x0861) updateCompareFlag(t,m && !m->turning);
		else if (m && isfinite(m_params[1].f) && isfinite(m_params[2].f)) {
			m->range=fminf(180.f,fabsf(m_params[2].f));
			m->targetTurn=remainderf(m_params[1].f-m->facing,360.f);
			m->turning=fabsf(m->targetTurn-m->turn)>.001f;
		}
		return 0;
	}
	case 0x0564: // MAKE_HELI_COME_CRASHING_DOWN
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) m_host->heliControl(m_params[0].i,op,0);
		return 0;
	case 0x07BB: // ACTIVATE_HELI_SPEED_CHEAT
	case 0x04D0: // SET_HELI_ORIENTATION
	case 0x04D1: // CLEAR_HELI_ORIENTATION
	case 0x04DF: // SET_HELI_STABILISER
	case 0x0853: { // SET_HELI_REACHED_TARGET_DISTANCE
		collectParams(t,op==0x04D1 ? 1 : 2);
		if (t.faulted) return 2;
		const float value=op==0x04D1 ? 0.f : op==0x04D0 ? m_params[1].f : float(m_params[1].i);
		if (m_host && isfinite(value)) m_host->heliControl(m_params[0].i,op,value);
		return 0;
	}
	case 0x0743: // HELI_LAND_AT_COORDS
	case 0x0780: // HELI_KEEP_ENTITY_IN_VIEW
		collectParams(t,op==0x0743 ? 6 : 5);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		if (op==0x0743) m_host->heliLand(m_params[0].i,m_params[1].f,m_params[2].f,
		                                  m_params[3].f,m_params[4].f,m_params[5].f);
		else m_host->heliView(m_params[0].i,m_params[1].i,m_params[2].i,m_params[3].f,m_params[4].f);
		return 0;
	case 0x06C0: // IS_VEHICLE_IN_SEARCHLIGHT
	case 0x07A9: { // IS_CHAR_IN_ANY_SEARCHLIGHT
		collectParams(t,op==0x06C0 ? 2 : 1);
		if (t.faulted) return 2;
		Searchlights::Point p;
		if (op==0x06C0) {
			auto* l=searchlights.get(m_params[0].i);
			const int h=m_params[1].i;
			updateCompareFlag(t,l && m_host && m_host->getCarPos(h,p.x,p.y,p.z) &&
			                  (l->area==13 || m_host->vehicleArea(h)==l->area) && l->contains(p));
		} else {
			int found=-1;
			const int h=m_params[0].i;
			if (m_host && m_host->getCharPos(h,p.x,p.y,p.z)) {
				const int area=m_host->charArea(h);
				for (const auto& l:searchlights.slots) if (l.handle && (l.area==13 || l.area==area) &&
				    l.contains(p)) { found=l.handle; break; }
			}
			storeGlobalOrLocalInt(found);
			if (!t.faulted) updateCompareFlag(t,found>0);
		}
		return 0;
	}
	case 0x06C4: // ADD_BLIP_FOR_SEARCHLIGHT
	case 0x06CA: // ATTACH_SEARCHLIGHT_TO_SEARCHLIGHT_OBJECT
	case 0x0941: // SET_SEARCHLIGHT_CLIP_IF_COLLIDING
	case 0x0A02: { // SWITCH_ON_GROUND_SEARCHLIGHT
		collectParams(t,op==0x06C4 ? 1 : op==0x06CA ? 7 : 2);
		if (t.faulted) return 2;
		auto* l=searchlights.get(m_params[0].i);
		if (op==0x06C4) {
			auto* radar=m_host ? m_host->scriptRadar() : nullptr;
			storeGlobalOrLocalInt(l && radar ? radar->add(ScriptRadar::Searchlight,l->handle,
			                     l->origin.x,l->origin.y,l->origin.z,l->area) : 0);
		} else if (m_host && l) {
			if (op==0x06CA) {
				const Searchlights::Point offset{m_params[4].f,m_params[5].f,m_params[6].f};
				if (!offset.valid()) return 0;
				for (int i=1;i<=3;++i) if (!m_host->doesObjectExist(m_params[i].i)) return 0;
				l->tower=m_params[1].i; l->housing=m_params[2].i; l->bulb=m_params[3].i;
				l->vehicle=0; l->offset=offset;
				if (!l->mount(*m_host)) { *l={}; return 0; }
			} else if (op==0x0941) l->clip=m_params[1].i!=0;
			else l->ground=m_params[1].i!=0;
			l->resolve(*m_host);
		}
		return 0;
	}
	case 0x0683: // ATTACH_CAR_TO_CAR
	case 0x0939: { // ATTACH_CAR_TO_OBJECT
		collectParams(t,8);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		for (int i=2; i<8; ++i) if (!isfinite(m_params[i].f)) return 0;
		ObjectPose local{};
		if (op!=0x0683 || m_params[2].f!=-1000.f)
			for (int i=0; i<3; ++i) local.pos[i]=m_params[i+2].f;
		local.rotate(m_params[5].f,m_params[6].f,m_params[7].f);
		const Parent kind=op==0x0683 ? Parent::Car : Parent::Object;
		m_host->linkCar(m_params[0].i,kind,m_params[1].i,local,false);
		return 0;
	}
	case 0x0684: // DETACH_CAR
		collectParams(t,5);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f) && isfinite(m_params[2].f) && isfinite(m_params[3].f))
			m_host->unlinkCar(m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f,m_params[4].i!=0);
		return 0;
	case 0x0893: // ATTACH_TRAILER_TO_CAB
	case 0x07AB: // IS_TRAILER_ATTACHED_TO_CAB
	case 0x07AC: { // DETACH_TRAILER_FROM_CAB
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,cab=m_params[1].i;
		const bool attached=m_host && m_host->towing(h,cab);
		if (op==0x07AB) updateCompareFlag(t,attached);
		else if (op==0x07AC) { if (attached) m_host->unlinkCar(h); }
		else if (m_host && !attached) m_host->linkCar(h,Parent::Car,cab,{},true);
		return 0;
	}
	case 0x096D: { // GET_CURRENT_CAR_MOD
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,slot=m_params[1].i;
		const auto* mods=m_host && h>0 && h<=MAX_SCRIPT_CARS ? m_host->carMods(h) : nullptr;
		const int part=mods && (unsigned)slot<17 ? mods->fitted[slot] : 0;
		storeGlobalOrLocalInt(part ? 999+part : -1);
		return 0;
	}
	case 0x06B1: // CREATE_SEARCHLIGHT
	case 0x06C1: { // CREATE_SEARCHLIGHT_ON_VEHICLE
		const int base=op==0x06C1;
		collectParams(t,8+base);
		if (t.faulted) return 2;
		const int vehicle=base ? m_params[0].i : 0;
		const auto* a=m_params+base;
		const Searchlights::Point start{a[0].f,a[1].f,a[2].f}, aim{a[3].f,a[4].f,a[5].f};
		const int h=m_host && (!base || vehicle>0) ? searchlights.create(*m_host,vehicle,start,aim,
			a[6+base].f,a[7-base].f) : -1;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x06B2: // DELETE_SEARCHLIGHT
	case 0x06B3: // DOES_SEARCHLIGHT_EXIST
	case 0x06B4: // MOVE_SEARCHLIGHT_BETWEEN_COORDS
	case 0x06B5: // POINT_SEARCHLIGHT_AT_COORD
	case 0x06B6: // POINT_SEARCHLIGHT_AT_CHAR
	case 0x06BF: // POINT_SEARCHLIGHT_AT_VEHICLE
	case 0x06B7: { // IS_CHAR_IN_SEARCHLIGHT
		const int count=op==0x06B4 ? 8 : op==0x06B5 ? 5 : op==0x06B7 ? 2 : op<=0x06B3 ? 1 : 3;
		collectParams(t,count);
		if (t.faulted) return 2;
		auto* l=searchlights.get(m_params[0].i);
		if (op==0x06B3) updateCompareFlag(t,l!=nullptr);
		else if (op==0x06B2) { if (l) *l={}; }
		else if (op==0x06B7) {
			Searchlights::Point p;
			const int actor=m_params[1].i;
			updateCompareFlag(t,l && m_host && m_host->getCharPos(actor,p.x,p.y,p.z) &&
			                  (l->area==13 || m_host->charArea(actor)==l->area) && l->contains(p));
		} else if (l && m_host && isfinite(m_params[count-1].f)) {
			const bool sweep=op==0x06B4;
			if (sweep || op==0x06B5) {
				const Searchlights::Point first{m_params[1].f,m_params[2].f,m_params[3].f};
				const Searchlights::Point last=sweep ? Searchlights::Point{m_params[4].f,m_params[5].f,m_params[6].f} : first;
				if (!first.valid() || !last.valid()) return 0;
				if (sweep) l->aim=l->other=first;
				l->goal=last;
				l->tracking=Parent::None;
			} else {
				l->tracking=op==0x06B6 ? Parent::Char : Parent::Car;
				l->target=m_params[1].i;
			}
			l->sweeping=sweep;
			l->speed=fabsf(m_params[count-1].f);
			if (sweep) l->resolve(*m_host);
			else l->tick(*m_host,0);
		}
		return 0;
	}
	case 0x0681: // ATTACH_OBJECT_TO_CAR
	case 0x069A: // ATTACH_OBJECT_TO_OBJECT
	case 0x069B: { // ATTACH_OBJECT_TO_CHAR
		collectParams(t, 8);
		if (t.faulted) return 2;
		for (int i=2;i<8;i++) if (!isfinite(m_params[i].f)) return 0;
		if (m_host) {
			const Parent kind = op == 0x0681 ? Parent::Car : op == 0x069A ? Parent::Object : Parent::Char;
			ObjectPose local;
			for (int i = 0; i < 3; ++i) local.pos[i] = m_params[i+2].f;
			local.rotate(m_params[5].f, m_params[6].f, m_params[7].f);
			if (kind == Parent::Object) currentObject(m_params[1].i);
			m_host->attachObject(m_params[0].i, kind, m_params[1].i, local);
		}
		return 0;
	}
	case 0x0682: { // DETACH_OBJECT
		collectParams(t, 5);
		auto* o = currentObject(m_params[0].i);
		if (o && o->parent != Parent::None) {
			o->detach();
			const float pitch = m_params[1].f * DEG_TO_RAD, yaw = m_params[2].f * DEG_TO_RAD;
			const float speed = m_params[3].f;
			o->velocity[0] = -sinf(yaw) * cosf(pitch) * speed;
			o->velocity[1] = cosf(yaw) * cosf(pitch) * speed;
			o->velocity[2] = sinf(pitch) * speed;
			o->angular[2] = m_params[4].i ? speed * 10 : 0;
			o->dynamic = true;
		}
		return 0;
	}
	case 0x0685: { // IS_OBJECT_ATTACHED
		collectParams(t, 1);
		const auto* o = currentObject(m_params[0].i);
		updateCompareFlag(t, o && o->parent != Parent::None);
		return 0;
	}
	case 0x01C4: // MARK_OBJECT_AS_NO_LONGER_NEEDED
	case 0x01C7: { // DONT_REMOVE_OBJECT
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr) {
			if (!o->released || op==0x01C7) o->unusedMs=0;
			o->released = op == 0x01C4;
			if (t.mapScript==Thread::Vending && o->released && o->model==-172) o->removal=Object::RemovalMs;
			o->mission = false;
		}
		return 0;
	}
	case 0x0407: // GET_OFFSET_FROM_CAR_IN_WORLD_COORDS
	case 0x04C4: { // GET_OFFSET_FROM_CHAR_IN_WORLD_COORDS
		collectParams(t, 4);
		ObjectPose pose{};
		const bool ok = !t.faulted && m_host && m_host->parentPose(op == 0x0407 ? Parent::Car : Parent::Char,
		                                                           m_params[0].i, pose);
		const float x = m_params[1].f, y = m_params[2].f, z = m_params[3].f;
		for (int i = 0; i < 3; ++i)
			m_params[i].f = ok ? pose.pos[i] + x*pose.basis[0][i] + y*pose.basis[1][i] + z*pose.basis[2][i] : 0;
		storeParams(t, 3);
		return 0;
	}
	case 0x0453: // SET_OBJECT_ROTATION
	case 0x0381: // SET_OBJECT_VELOCITY
	case 0x05A7: // ADD_VELOCITY_RELATIVE_TO_OBJECT_VELOCITY
	case 0x038C: // ADD_TO_OBJECT_VELOCITY
	case 0x0400: { // GET_OFFSET_FROM_OBJECT_IN_WORLD_COORDS
		collectParams(t, 4);
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		const float x = m_params[1].f, y = m_params[2].f, z = m_params[3].f;
		if (op == 0x0400) {
			o = currentObject(m_params[0].i);
			for (int i = 0; i < 3; ++i)
				m_params[i].f = o ? o->pos[i] + x*o->basis[0][i] + y*o->basis[1][i] + z*o->basis[2][i] : 0;
			storeParams(t, 3);
		} else if (o && op == 0x05A7) {
			if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
			for (int i=0; i<3; ++i)
				o->velocity[i] += x*o->basis[0][i] + y*o->basis[1][i] + z*o->basis[2][i];
			o->dynamic = true;
		} else if (o && op == 0x0453) {
			contacts::recent.forgetObject(m_params[0].i);
			o->rotate(x, y, z);
		} else if (o && !t.faulted) o->setMotion(false,op==0x038C,x,y,z);
		return 0;
	}
	case 0x08FF: // HAS_OBJECT_BEEN_DAMAGED_BY_WEAPON
	case 0x0900: { // CLEAR_OBJECT_LAST_WEAPON_DAMAGE
		collectParams(t, op == 0x08FF ? 2 : 1);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (op == 0x08FF) updateCompareFlag(t, o && o->matchesCause(m_params[1].i));
		else if (o) o->cause = 0;
		return 0;
	}
	case 0x0875: // SET_OBJECT_ONLY_DAMAGED_BY_PLAYER
	case 0x0418: // SET_OBJECT_DRAW_LAST
	case 0x0654: // SET_OBJECT_RENDER_SCORCHED
	case 0x0750: // SET_OBJECT_VISIBLE
	case 0x0566: // SET_OBJECT_AREA_VISIBLE
	case 0x0905: // LOCK_DOOR
	case 0x0382: // SET_OBJECT_COLLISION
	case 0x0550: // FREEZE_OBJECT_POSITION
	case 0x0392: // SET_OBJECT_DYNAMIC
	case 0x04D9: // SET_OBJECT_RECORDS_COLLISIONS
	case 0x07F7: // SET_OBJECT_COLLISION_DAMAGE_EFFECT
	case 0x09CA: // SET_OBJECT_PROOFS
	case 0x071F: { // SET_OBJECT_HEALTH
		collectParams(t, op == 0x09CA ? 6 : 2);
		if (t.faulted) return 2;
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (!o) return 0;
		const int value = m_params[1].i;
		switch (op) {
		case 0x0418: o->drawLast = value != 0; break;
		case 0x0654: o->scorched = value != 0; break;
		case 0x0750: o->visible = value != 0; break;
		case 0x0566: o->area = value; break;
		case 0x0382:
			m_host->setObjectCollision(m_params[0].i,value!=0);
			break;
		case 0x0550: o->frozen = value != 0; break;
		case 0x0905:
			o->door=true;
			o->locked=value!=0;
			o->stopTurning();
			break;
		case 0x0392: o->setDynamic(value!=0); break;
		case 0x04D9: o->record = value != 0; o->collided = false; break;
		case 0x07F7: o->breakable = value != 0; break;
		case 0x0875: o->rules.set(EntityRules::OnlyPlayer, value ? EntityRules::OnlyPlayer : 0); break;
		case 0x09CA:
			o->rules.set(EntityRules::Proofs, 0);
			for (int i = 0; i < 5; ++i) if (m_params[i+1].i) o->rules.flags |= 1 << i;
			break;
		case 0x071F: o->setHealth(value); break;
		}
		o->dirty = true;
		return 0;
	}
	case 0x071E: // GET_OBJECT_HEALTH
	case 0x0366: // HAS_OBJECT_BEEN_DAMAGED
	case 0x04DA: { // HAS_OBJECT_COLLIDED_WITH_ANYTHING
		collectParams(t, 1);
		auto* o = m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		if (op == 0x071E) storeGlobalOrLocalInt(o ? o->health : 0);
		else updateCompareFlag(t, o && (op == 0x0366 ? o->damaged : o->collided));
		return 0;
	}
	case 0x07F0: // HAS_OBJECT_OF_TYPE_BEEN_SMASHED
	case 0x0716: { // IS_CLOSEST_OBJECT_OF_TYPE_SMASHED_OR_DAMAGED
		const bool any=op==0x07F0;
		collectParams(t,any ? 5 : 7);
		if (t.faulted) return 2;
		const int mask=((any || m_params[5].i) ? Host::Smashed : 0) |
		               ((!any && m_params[6].i) ? Host::Damaged : 0);
		updateCompareFlag(t,mask && m_host && (mask & m_host->objectState(m_params[4].i,
			m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,any)));
		return 0;
	}
	case 0x0176: { // GET_OBJECT_HEADING handle -> deg
		collectParams(t, 1);
		const auto* o = currentObject(m_params[0].i);
		storeGlobalOrLocalFloat(o ? o->heading : 0.0f);
		return 0;
	}
	case 0x0177: // SET_OBJECT_HEADING handle deg
		collectParams(t, 2);
		if (m_host) m_host->setObjectHeading(m_params[0].i, m_params[1].f);
		return 0;
	case 0x014B: // CREATE_CAR_GENERATOR
	case 0x09E2: { // CREATE_CAR_GENERATOR_WITH_PLATE
		collectParams(t, 12);
		if (t.faulted) return 2;
		CarGenerator gen{};
		gen.x = m_params[0].f;
		gen.y = m_params[1].f;
		gen.z = m_params[2].f;
		gen.heading = m_params[3].f;
		gen.modelId = m_params[4].i;
		gen.prim = m_params[5].i;
		gen.sec = m_params[6].i;
		gen.forceSpawn = m_params[7].i != 0;
		auto clamp = [](int n, int max) { return n < 0 ? 0 : n > max ? max : n; };
		gen.alarmChance = clamp(m_params[8].i, 100);
		gen.lockChance = clamp(m_params[9].i, 100);
		gen.minDelay = clamp(m_params[10].i, 65535);
		gen.maxDelay = clamp(m_params[11].i, 65535);
		if (gen.maxDelay < gen.minDelay) gen.maxDelay = gen.minDelay;
#ifdef ARM9
		if (op == 0x09E2 && !skipOneParam(t, false)) return 2;
#else
		if (op == 0x09E2) readTextLabel(t,gen.plate,sizeof gen.plate);
#endif
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->createCarGenerator(gen) : 0);
		return 0;
	}
	case 0x014C: // SWITCH_CAR_GENERATOR handle amount
		collectParams(t, 2);
		if (m_host) m_host->switchCarGenerator(m_params[0].i, m_params[1].i);
		return 0;
	case 0x0615: // OPEN_SEQUENCE_TASK
		storeGlobalOrLocalInt(openSequence(t));
		return 0;
	case 0x0616: { // CLOSE_SEQUENCE_TASK
		collectParams(t, 1);
		if (auto* s = sequence(t.recording); s && s->handle == m_params[0].i) {
			s->closed = true;
			t.recording = 0;
		}
		return 0;
	}
	case 0x061B: // CLEAR_SEQUENCE_TASK
		collectParams(t, 1);
		clearSequence(sequence(m_params[0].i));
		if (t.recording == m_params[0].i) t.recording = 0;
		return 0;
	case 0x0643: // SET_SEQUENCE_TO_REPEAT
		collectParams(t, 2);
		if (auto* s = sequence(m_params[0].i)) s->repeat = m_params[1].i != 0;
		return 0;
	case 0x087D: { // SET_GROUP_SEQUENCE
		collectParams(t,2);
		if (t.faulted) return 2;
		const auto* g=m_groups.find(m_params[0].i);
		auto* s=sequence(m_params[1].i);
		if (g && s && s->closed)
			for (int actor : g->members) if (actor>0) perform(t,actor,s,0,-1,GroupStage);
		return 0;
	}
	case 0x0618: case 0x07A0: // PERFORM_SEQUENCE_TASK[_FROM_PROGRESS]
		collectParams(t, op == 0x0618 ? 2 : 4);
		perform(t, m_params[0].i, sequence(m_params[1].i),
		        op == 0x0618 ? 0 : m_params[2].i, op == 0x0618 ? -1 : m_params[3].i);
		return 0;
	case 0x0646: case 0x07A4: { // GET_SEQUENCE_PROGRESS[_RECURSIVE]
		collectParams(t, 1);
		auto* r = running(m_params[0].i);
		m_params[0].i = r ? r->stack[0].index : -1;
		m_params[1].i = r && r->depth > 1 ? r->stack[1].index : -1;
		storeParams(t, op == 0x0646 ? 1 : 2);
		return 0;
	}
	case 0x06E2: // TASK_GO_TO_OBJECT
	case 0x07C9: { // TASK_COMPLEX_PICKUP_OBJECT
		collectParams(t,op == 0x06E2 ? 4 : 2);
		if (t.faulted) return 2;
		if (op==0x06E2 && !isfinite(m_params[3].f)) return 0;
		Task task{};
		task.op = op;
		task.args[0] = m_params[1];
		task.args[1].i = op == 0x06E2 ? m_params[2].i : -1;
		task.args[2].f = op == 0x06E2 ? fmaxf(.4f,m_params[3].f) : 1.2f;
		submit(t,m_params[0].i,task);
		return 0;
	}
	case 0x070B: case 0x09A1: // DROP_OBJECT / DROP_SECOND_OBJECT
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host) m_host->dropHeld(m_params[0].i,op == 0x070B ? 1 : 2,m_params[1].i != 0);
		return 0;
	case 0x0737: { // IS_CHAR_HOLDING_OBJECT
		collectParams(t,2);
		if (t.faulted) return 2;
		const auto* o = m_host ? m_host->objects.get(m_params[1].i) : nullptr;
		updateCompareFlag(t,o && o->hand && o->parent == Parent::Char && o->parentHandle == m_params[0].i);
		return 0;
	}
	case 0x09A0: // TASK_PICK_UP_SECOND_OBJECT
	case 0x070A: { // TASK_PICK_UP_OBJECT
		collectParams(t,7);
		if (t.faulted) return 2;
		const int actor = m_params[0].i;
		Task task{};
		task.op = op;
		task.carry = {};
		auto& c = task.carry;
		c.object = m_params[1].i;
		for (int i=0; i<3; ++i) c.offset[i] = m_params[i+2].f;
		c.bone = m_params[5].i;
		c.orientation = m_params[6].i;
		readTextLabel(t,c.name,sizeof c.name);
		readTextLabel(t,c.block,sizeof c.block);
		collectParams(t,1);
		if (t.faulted) return 2;
		c.ms = m_params[0].i;
		submit(t,actor,task);
		return 0;
	}
	case 0x07CD: // TASK_CHAR_SLIDE_TO_COORD
	case 0x0804: // TASK_CHAR_SLIDE_TO_COORD_AND_PLAY_ANIM
	case 0x0829: // TASK_DIE_NAMED_ANIM
	case 0x088A: // TASK_PLAY_ANIM_WITH_FLAGS
	case 0x0A1A: // TASK_PLAY_ANIM_SECONDARY
	case 0x0605: // TASK_PLAY_ANIM
	case 0x0812: { // TASK_PLAY_ANIM_NON_INTERRUPTABLE
		const bool slide=op==0x0804 || op==0x07CD;
		collectParams(t,slide ? 6 : 1);
		if (t.faulted) return 2;
		const int actor = m_params[0].i;
		Task task{};
		task.op = op;
		if (slide) {
			task.slide = {{}, m_params[1].f, m_params[2].f, m_params[3].f, m_params[4].f,
			              m_params[5].f > 0 ? m_params[5].f : 1.f};
		} else task.anim = {};
		auto& a = slide ? task.slide.clip : task.anim;
		if (op==0x07CD) {
			const auto& s=task.slide;
			if (!isfinite(s.x) || !isfinite(s.y) || !isfinite(s.z) || !isfinite(s.heading) || !isfinite(s.speed)) return 0;
			a.task=op;
			submit(t,actor,task);
			return 0;
		}
		readTextLabel(t, a.name, sizeof a.name);
		readTextLabel(t, a.block, sizeof a.block);
		collectParams(t, op == 0x0829 ? 2 : op == 0x088A ? 8 : 6);
		if (t.faulted) return 2;
		if (op == 0x0804 && (!isfinite(task.slide.x) || !isfinite(task.slide.y) ||
		    !isfinite(task.slide.z) || !isfinite(task.slide.heading) || !isfinite(task.slide.speed))) return 0;
		if (t.mapScript==Thread::Vending && slide) {
			// The cabinet origin is above the pavement. CJ's DS position is at his feet.
			float x,y;
			m_host->getPlayerPos(x,y,task.slide.z);
		}
		a.task = op;
		a.blend = m_params[0].f;
		if (op == 0x0829) {
			a.ms = m_params[1].i;
			a.lockX = a.lockY = a.hold = true;
		} else {
			a.loop = m_params[1].i != 0;
			a.lockX = m_params[2].i != 0;
			a.lockY = m_params[3].i != 0;
			a.hold = m_params[4].i != 0;
			a.ms = m_params[5].i;
			if (op == 0x088A) {
				a.disableForce = m_params[6].i != 0;
				a.disableLockZ = m_params[7].i != 0;
			}
		}
		submit(t, actor, task);
		return 0;
	}
	case 0x0393: // SET_CHAR_ANIM_SPEED
	case 0x0611: // IS_CHAR_PLAYING_ANIM
	case 0x0612: // SET_CHAR_ANIM_PLAYING_FLAG
	case 0x0613: // GET_CHAR_ANIM_CURRENT_TIME
	case 0x0614: // SET_CHAR_ANIM_CURRENT_TIME
	case 0x061A: { // GET_CHAR_ANIM_TOTAL_TIME
		collectParams(t, 1);
		const int actor = m_params[0].i;
		char name[32];
		readTextLabel(t, name, sizeof name);
		float value = 0;
		if (op == 0x0393 || op == 0x0612 || op == 0x0614) {
			collectParams(t, 1);
			value = op == 0x0612 ? (float)m_params[0].i : m_params[0].f;
		}
		if (t.faulted) return 2;
		const float result = m_host ? m_host->animationCommand(actor, op, name, value) : 0;
		if (op == 0x0611) updateCompareFlag(t, result != 0);
		else if (op == 0x0613 || op == 0x061A) storeGlobalOrLocalFloat(result);
		return 0;
	}
	case 0x062E: // GET_SCRIPT_TASK_STATUS
		collectParams(t, 2);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(scriptTaskStatus(m_params[0].i,m_params[1].i));
		return 0;
	case 0x0717: // START_SETTING_UP_CONVERSATION
		collectParams(t, 1);
		clearConversation();
		m_chat.actor = m_params[0].i;
		m_chat.building = true;
		return 0;
	case 0x09A4: // SET_UP_CONVERSATION_NODE_WITH_SPEECH
	case 0x09AA: // SET_UP_CONVERSATION_END_NODE_WITH_SPEECH
	case 0x0A18: // SET_UP_CONVERSATION_NODE_WITH_SCRIPTED_SPEECH
	case 0x0A3C: { // SET_UP_CONVERSATION_END_NODE_WITH_SCRIPTED_SPEECH
		Conversation::Node node{};
		node.terminal = op == 0x09AA || op == 0x0A3C;
		node.scripted = op == 0x0A18 || op == 0x0A3C;
		readTextLabel(t, node.key, sizeof node.key);
		if (!node.terminal) for (auto& label : node.answer) readTextLabel(t, label, sizeof label);
		const int n = node.terminal ? 1 : 3;
		collectParams(t, n);
		for (int i = 0; i < n; ++i) node.sound[i] = m_params[i].i;
		if (!t.faulted && m_chat.building && m_chat.count < Conversation::Capacity)
			m_chat.nodes[m_chat.count++] = node;
		return 0;
	}
	case 0x0719: // FINISH_SETTING_UP_CONVERSATION
	case 0x0A47: // FINISH_SETTING_UP_CONVERSATION_NO_SUBTITLES
		if (m_chat.building) {
			m_chat.building = false;
			m_chat.enabled = true;
			m_chat.captions = op == 0x0719;
		}
		return 0;
	case 0x071A: { // IS_CONVERSATION_AT_NODE
		collectParams(t, 1);
		char key[17];
		readTextLabel(t, key, sizeof key);
		updateCompareFlag(t, !t.faulted && m_params[0].i == m_chat.actor && *key && eqNoCase(m_chat.key(), key));
		return 0;
	}
	case 0x089B: // IS_PLAYER_IN_POSITION_FOR_CONVERSATION
		collectParams(t, 1);
		updateCompareFlag(t, canConverse(m_params[0].i) && m_chat.stage != Conversation::Done);
		return 0;
	case 0x089C: // ENABLE_CONVERSATION
		collectParams(t, 2);
		if (m_params[0].i == m_chat.actor) {
			m_chat.enabled = m_params[1].i != 0;
			if (!m_chat.enabled) { m_chat.nearby = false; clearVoice(0); }
		}
		return 0;
	case 0x08ED: // CLEAR_CONVERSATION_FOR_CHAR
		collectParams(t, 1);
		if (m_params[0].i == m_chat.actor) clearConversation();
		return 0;
	case 0x09C8: // ARE_SUBTITLES_SWITCHED_ON
		updateCompareFlag(t, m_host && m_host->subtitlesOn());
		return 0;
	case 0x0947: // SET_CHAR_SAY_CONTEXT
	case 0x09D5: // SET_CHAR_SAY_CONTEXT_IMPORTANT
	case 0x09D6: // SET_CHAR_SAY_SCRIPT
	case 0x09AB: { // RANDOM_PASSENGER_SAY
		const bool flags=op==0x09D5 || op==0x09D6;
		collectParams(t,flags ? 5 : 2);
		if (t.faulted) return 2;
		const int h=m_params[0].i,sound=m_params[1].i;
		if (op==0x09AB) {
			const int seats=m_host ? m_host->passengerCapacity(h) : 0;
			if (seats<=0) return 0;
			const int first=nextRand()%seats;
			for (int k=0;k<seats;++k) {
				const int actor=m_host->seatOccupant(h,(first+k)%seats);
				if (actor>0 && say(actor,sound,op)>=0) break;
			}
			return 0;
		}
		const int result=say(h,sound,op,flags && m_params[2].i,flags && m_params[3].i,flags && m_params[4].i);
		if (op!=0x09D6) storeGlobalOrLocalInt(result);
		return 0;
	}
	case 0x09F5: // SHUT_ALL_CHARS_UP
		collectParams(t, 1);
		m_silence = m_params[0].i != 0;
		if (m_silence) for (int i=5;i<VoiceCount;++i) if (m_voices[i].speechOp) clearVoice(i);
		return 0;
	case 0x0489: // SHUT_CHAR_UP
	case 0x0A09: // SHUT_CHAR_UP_FOR_SCRIPTED_SPEECH
	case 0x094E: // DISABLE_CHAR_SPEECH
	case 0x094F: { // ENABLE_CHAR_SPEECH
		collectParams(t, op == 0x094F ? 1 : 2);
		if (t.faulted) return 2;
		const int i = speechIndex(m_params[0].i);
		if (i < 0 || !m_host || !m_host->doesCharExist(m_params[0].i)) return 0;
		const uint8_t bit = op == 0x0489 ? 1 : op == 0x0A09 ? 2 : 4;
		const bool mute = op == 0x094E || (op != 0x094F && m_params[1].i);
		if (mute) m_mutes[i] |= bit;
		else m_mutes[i] &= ~bit;
		if (mute && (op!=0x094E || m_params[1].i)) {
			const int actor=m_params[0].i,slot=speechSlot(actor);
			if (slot>=0 && (bit!=2 || m_voices[slot].speechOp!=0x09D6)) clearVoice(slot);
			if (m_chat.speaker()==actor && (bit!=2 || !m_chat.nodes[m_chat.index].scripted)) clearVoice(0);
		}
		return 0;
	}
	case 0x094D: { // IS_CHAR_TALKING
		collectParams(t,1);
		if (t.faulted) return 2;
		const int actor=m_params[0].i,slot=speechSlot(actor);
		updateCompareFlag(t,(m_chat.visible() && m_chat.speaker()==actor && m_voices[0].playing) ||
		                    (slot>=0 && m_voices[slot].playing));
		return 0;
	}
	case 0x03D7: // SET_MISSION_AUDIO_POSITION
	case 0x0949: // ATTACH_MISSION_AUDIO_TO_CHAR
	case 0x097C: // ATTACH_MISSION_AUDIO_TO_OBJECT
	case 0x0A16: // ATTACH_MISSION_AUDIO_TO_CAR
	case 0x018C: // ADD_ONE_OFF_SOUND
	case 0x097A: // REPORT_MISSION_AUDIO_EVENT_AT_POSITION
	case 0x097B: // REPORT_MISSION_AUDIO_EVENT_AT_OBJECT
	case 0x09F1: // REPORT_MISSION_AUDIO_EVENT_AT_CHAR
	case 0x09F7: { // REPORT_MISSION_AUDIO_EVENT_AT_CAR
		const bool report = op == 0x018C || op == 0x097A || op == 0x097B || op == 0x09F1 || op == 0x09F7;
		const bool point = op == 0x03D7 || op == 0x097A || op == 0x018C;
		collectParams(t,point ? 4 : 2);
		if (t.faulted) return 2;
		if (!m_host) return 0;
		AudioSource src{};
		src.spatial = true;
		if (point) {
			for (int i=0; i<3; ++i) src.xyz[i] = m_params[i + (report ? 0 : 1)].f;
		} else {
			src.parent = op == 0x0949 || op == 0x09F1 ? Parent::Char :
			             op == 0x0A16 || op == 0x09F7 ? Parent::Car : Parent::Object;
			src.handle = m_params[report ? 0 : 1].i;
			if (!position(src.parent,src.handle,src.xyz)) return 0;
		}
		if (!report) {
			const int slot = m_params[0].i;
			if (slot < 1 || slot > 4) return 0;
			auto& v = m_voices[slot];
			v.source = src;
			if (v.playing) m_host->positionVoice(slot,src.xyz);
			return 0;
		}
		const int event = m_params[point ? 3 : 1].i;
		if (event == 1000 || event == 1001) {
			m_rules.muteHelis = event == 1000;
			return 0;
		}
		if (point && m_host->oneOffSound(event,src.xyz)) return 0;
		if (const int track=ScriptEvent::track(event)) {
			if (track<0 || m_host->scriptAudioAvailable()) m_host->missionAmbience(track);
			return 0;
		}
		if (const int stop=ScriptEvent::stops(event))
			for (int i=5;i<VoiceCount;++i) if (m_voices[i].event==stop) clearVoice(i);
		const auto clip=ScriptEvent::clip(event);
		if (!clip.bank || !m_host->scriptAudioAvailable()) return 0;
		if (clip.bank==59 || clip.bank==60 || event==1134 || event==1164 ||
			    (op==0x097A && !src.xyz[0] && !src.xyz[1] && !src.xyz[2])) src={};
		if (src.spatial && (!isfinite(src.xyz[0]) || !isfinite(src.xyz[1]) || !isfinite(src.xyz[2]))) return 0;
		if (ScriptEvent::loop(event)) {
			for (int i=5;i<VoiceCount;++i) if (m_voices[i].event==event && m_voices[i].busy()) {
				m_voices[i].source=src;
				return 0;
			}
		}
		for (int i=5; i<VoiceCount; ++i) {
			auto& v = m_voices[i];
			if (v.busy()) continue;
			v = {};
			v.clip = clip;
			v.event = event;
			for (int j=1;j<=4;++j) {
				const auto& bank=m_voices[j].clip;
				if (bank.whole() && bank.bank==clip.bank) { v.bankSlot=j; break; }
			}
			v.source = src;
			v.requested = true;
			serviceVoice(i,0);
			break;
		}
		return 0;
	}
	case 0x03CF: // LOAD_MISSION_AUDIO
	case 0x03D0: // HAS_MISSION_AUDIO_LOADED
	case 0x03D1: // PLAY_MISSION_AUDIO
	case 0x03D2: // HAS_MISSION_AUDIO_FINISHED
	case 0x040D: { // CLEAR_MISSION_AUDIO
		collectParams(t, op == 0x03CF ? 2 : 1);
		if (t.faulted) return 2;
		const int slot = m_params[0].i;
		if (slot < 1 || slot > 4) {
			if (op == 0x03D0 || op == 0x03D2) updateCompareFlag(t, op == 0x03D2);
			return 0;
		}
		auto& v = m_voices[slot];
		if (op == 0x03CF) loadVoice(slot, VoiceClip::mission(m_params[1].i), false);
		else if (op == 0x03D0) updateCompareFlag(t, v.ready || v.unavailable);
		else if (op == 0x03D2) {
			// A loaded sample has not finished until playback actually ends.
			// Whole banks instead track all one-shots linked to the slot.
			bool done = !v.clip.bank || v.unavailable || v.ended;
			if (v.clip.whole()) {
				done = v.ready;
				for (int i=5; i<VoiceCount && done; ++i)
					if (m_voices[i].bankSlot == slot && m_voices[i].busy()) done = false;
			}
			updateCompareFlag(t, done);
		}
		else if (op == 0x040D) clearVoice(slot);
		else if (v.clip.bank && !v.clip.whole()) {
			if (v.playing || v.requested) return 0;
			v.requested = true;
			v.ended = false;
			v.waitMs = 0;
			serviceVoice(slot,0);
		}
		return 0;
	}
	case 0x0912: // SET_MESSAGE_FORMATTING
	case 0x0989: // SET_HELP_MESSAGE_BOX_SIZE
	case 0x0A2D: // DRAW_ODDJOB_TITLE_BEFORE_FADE
		collectParams(t,op == 0x0912 ? 3 : 1);
		if (t.faulted) return 2;
		if (op == 0x0912) {
			m_hud.customPosition = m_params[0].i != 0;
			m_hud.margin = m_params[1].i;
			m_hud.messageWidth = m_params[2].i;
		} else if (op == 0x0989) m_hud.helpWidth = m_params[0].i;
		else m_hud.titleBeforeFade = m_params[0].i != 0;
		return 0;
	case 0x0A08: { // GET_STRING_WIDTH_WITH_NUMBER
		char key[17],text[256];
		readTextLabel(t,key,sizeof key);
		collectParams(t,1);
		if (t.faulted) return 2;
		const char* source=m_host ? m_host->messageText(key) : nullptr;
		if (source) formatGxt(source,&m_params[0].i,1,nullptr,text,sizeof text);
		storeGlobalOrLocalInt(source ? m_host->formattedWidth(text,m_text.style) : 0);
		return 0;
	}
	case 0x09FD: { // GET_STRING_WIDTH
		char key[17]{};
		readTextLabel(t,key,sizeof key);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->stringWidth(key,m_text.style) : 0);
		return 0;
	}
	case 0x0937: { // DRAW_WINDOW
		collectParams(t,4);
		if (t.faulted) return 2;
		TextWindow w{m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,{},0};
		readTextLabel(t,w.key,sizeof w.key);
		if (t.faulted) return 2;
		collectParams(t,1);
		if (t.faulted) return 2;
		w.layer = m_params[0].i;
		m_text.window(w);
		return 0;
	}
	case 0x03F0: // USE_TEXT_COMMANDS
		collectParams(t, 1);
		if (!t.faulted) {
			m_text.enabled = m_params[0].i != 0;
			if (!m_text.enabled) {
				m_text.count = m_text.windowCount = 0;
				m_text.style = {};
			}
		}
		return 0;
	case 0x033F: case 0x0340: case 0x0341: case 0x0342: case 0x0343:
	case 0x0344: case 0x0345: case 0x0348: case 0x0349: case 0x03E0:
	case 0x03E4: case 0x060D: case 0x081C: {
		const int n = op == 0x033F ? 2 : op == 0x0340 ? 4 : (op == 0x060D || op == 0x081C) ? 5 : 1;
		collectParams(t, n);
		if (t.faulted) return 2;
		auto& s = m_text.style;
		const bool on = m_params[0].i != 0;
		switch (op) {
		case 0x033F: s.setScale(m_params[0].f, m_params[1].f); break;
		case 0x0340: s.colour = {byte(m_params[0].i), byte(m_params[1].i), byte(m_params[2].i), byte(m_params[3].i)}; break;
		case 0x0341: s.justify = on; break;
		case 0x0342: s.centre = on; if (on) s.right = false; break;
		case 0x0343: s.wrap = m_params[0].f; break;
		case 0x0344: s.centreSize = m_params[0].f; break;
		case 0x0345: s.background = on; break;
		case 0x0348: s.proportional = on; break;
		case 0x0349: s.font = byte(m_params[0].i); break;
		case 0x03E0: s.beforeFade = on; break;
		case 0x03E4: s.right = on; if (on) s.centre = false; break;
		case 0x060D: case 0x081C:
			if (op == 0x060D) s.shadow = byte(m_params[0].i);
			else s.edge = byte(m_params[0].i);
			s.drop = {byte(m_params[1].i), byte(m_params[2].i), byte(m_params[3].i), byte(m_params[4].i)};
			break;
		}
		return 0;
	}
	case 0x033E: case 0x045A: case 0x045B: case 0x07FC: { // DISPLAY_TEXT variants
		collectParams(t, 2);
		TextDraw line{};
		line.x = m_params[0].f;
		line.y = m_params[1].f;
		readTextLabel(t, line.key, sizeof line.key);
		line.count = op == 0x033E ? 0 : op == 0x045A ? 1 : 2;
		if (line.count) collectParams(t, line.count);
		if (t.faulted) return 2;
		if (op == 0x07FC) {
			const float value = m_params[0].f;
			if (!(value >= -2147483648.f && value < 2147483648.f)) return 0;
			line.numbers[0] = (int32_t)value;
			int factor = 1;
			for (int i = 0; i < m_params[1].i && i < 6; ++i) factor *= 10;
			line.numbers[1] = (int32_t)(fabsf(value - line.numbers[0]) * factor);
		} else for (int i = 0; i < line.count; ++i) line.numbers[i] = m_params[i].i;
		if (m_text.enabled && m_text.count < TextCommands::MAX_LINES && line.key[0] &&
		    line.x >= -640 && line.x <= 1280 && line.y >= -480 && line.y < 480 &&
		    m_text.style.width > 0 && m_text.style.height > 0 && m_text.style.colour.a) {
			line.style = m_text.style;
			m_text.lines[m_text.count++] = line;
		}
		return 0;
	}
	case 0x014E: // DISPLAY_ONSCREEN_TIMER
	case 0x014F: // CLEAR_ONSCREEN_TIMER
	case 0x0151: // CLEAR_ONSCREEN_COUNTER
	case 0x03C3: // DISPLAY_ONSCREEN_TIMER_WITH_STRING
	case 0x03C4: // DISPLAY_ONSCREEN_COUNTER_WITH_STRING
	case 0x04F7: // DISPLAY_NTH_ONSCREEN_COUNTER_WITH_STRING
	case 0x059C: // SET_ONSCREEN_COUNTER_FLASH_WHEN_FIRST_DISPLAYED
	case 0x0890: { // SET_TIMER_BEEP_COUNTDOWN_TIME
		Param* ref = varPtr(t, 4);
		if (t.faulted) return 0;
		if (op == 0x014F || op == 0x0151) {
			if (op == 0x014F) {
				if (m_hud.timer.ref == ref) m_hud.timer = {};
			} else for (auto& c : m_hud.counters) if (c.ref == ref) c = {};
			return 0;
		}
		collectParams(t, op == 0x04F7 ? 2 : 1);
		HudValue entry{};
		if (op == 0x03C3 || op == 0x03C4 || op == 0x04F7)
			readTextLabel(t, entry.key, sizeof entry.key);
		if (!ref || t.faulted) return 0;
		entry.ref = ref;
		entry.alternate = m_params[0].i != 0;
		if (op == 0x0890) {
			if (m_hud.timer.ref == ref) m_hud.beepSeconds = m_params[0].i;
		} else if (op == 0x059C) {
			for (auto& c : m_hud.counters)
				if (c.ref == ref) c.flashMs = entry.alternate ? 1000 : 0;
		} else if (op == 0x014E || op == 0x03C3) {
			m_hud.timer = entry;
			m_hud.beepSeconds = 0;
		} else {
			const int slot = op == 0x04F7 ? m_params[1].i : 0;
			if (slot >= 0 && slot < 4) m_hud.counters[slot] = entry;
		}
		return 0;
	}
	case 0x0396: // FREEZE_ONSCREEN_TIMER
	case 0x08F8: // SHOW_UPDATE_STATS
	case 0x09EE: // FORCE_BIG_MESSAGE_AND_COUNTER
		collectParams(t, 1);
		if (op == 0x0396) m_hud.frozen = m_params[0].i != 0;
		else if (op == 0x09EE) m_hud.force = m_params[0].i != 0;
		else {
			m_hud.showStats = m_params[0].i != 0;
			if (!m_hud.showStats) m_hud.statMs = 0;
		}
		return 0;
	case 0x03D5: // CLEAR_THIS_PRINT
	case 0x03D6: // CLEAR_THIS_BIG_PRINT
	case 0x0A2A: { // IS_THIS_HELP_MESSAGE_BEING_DISPLAYED
		char key[17];
		readTextLabel(t, key, sizeof key);
		if (t.faulted) return 2;
		if (op == 0x0A2A) updateCompareFlag(t, m_hud.help.active() && eqNoCase(key, m_hud.help.key));
		else {
			clearMessage(op==0x03D6,key,nullptr);
			if (op==0x03D5 && m_host && *key) m_host->clearPrint(key);
		}
		return 0;
	}
	case 0x0A0E: { // CLEAR_THIS_PRINT_BIG_NOW
		collectParams(t,1);
		if (t.faulted) return 2;
		const int style=m_params[0].i;
		clearMessage(true,nullptr,&style);
		return 0;
	}
	case 0x03EB: // CLEAR_SMALL_PRINTS
	case 0x00BE: // CLEAR_PRINTS
		clearMessage(false,nullptr,nullptr);
		if (m_host) m_host->clearPrints();
		if (op==0x00BE) clearMessage(true,nullptr,nullptr);
		return 0;
	case 0x09BD: // SET_MINIGAME_IN_PROGRESS
	case 0x0A44: // DISPLAY_NON_MINIGAME_HELP_MESSAGES
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (op == 0x09BD) {
			m_minigame = m_params[0].i ? &t : nullptr;
			m_allowOtherHelp = false;
		} else m_allowOtherHelp = m_params[0].i != 0;
		return 0;
	case 0x09BE: // IS_MINIGAME_IN_PROGRESS
		updateCompareFlag(t, inMinigame());
		return 0;
	case 0x03E6: // CLEAR_HELP
		if (!inMinigame() || m_allowOtherHelp || m_minigame == &t) m_hud.help = {};
		return 0;
	case 0x08FE: // IS_HELP_MESSAGE_BEING_DISPLAYED
		updateCompareFlag(t, m_hud.help.active());
		return 0;
	case 0x076F: // IS_MESSAGE_BEING_DISPLAYED
		updateCompareFlag(t, m_hud.small.active() || m_hud.big.active());
		return 0;
	case 0x03E5: // PRINT_HELP
	case 0x0512: // PRINT_HELP_FOREVER
	case 0x0513: { // PRINT_HELP_FOREVER_WITH_NUMBER
		char key[17];
		readTextLabel(t, key, sizeof key);
		if (op == 0x0513) collectParams(t, 1);
		if (t.faulted) return 2;
		if (inMinigame() && !m_allowOtherHelp && m_minigame != &t) return 0;
		m_hud.help.set(key, op == 0x03E5 ? 4000 : 0, 0, op == 0x0513,
		                               op == 0x0513 ? m_params[0].i : 0);
		return 0;
	}
	case 0x09C1: // ADD_NEXT_MESSAGE_TO_PREVIOUS_BRIEFS
		collectParams(t,1);
		if (t.faulted) return 2;
		m_hud.rememberNext=m_params[0].i!=0;
		return 0;
	case 0x0217: // PRINT_BIG_Q
	case 0x02FF: // PRINT_WITH_3_NUMBERS
	case 0x0302: // PRINT_WITH_4_NUMBERS
	case 0x0303: // PRINT_WITH_4_NUMBERS_NOW
	case 0x0308: // PRINT_WITH_6_NUMBERS
	case 0x0384: // PRINT_STRING_IN_STRING_NOW
	case 0x00BA: // PRINT_BIG
	case 0x00BB: // PRINT
	case 0x00BC: // PRINT_NOW
	case 0x01E3: // PRINT_WITH_NUMBER_BIG
	case 0x01E4: // PRINT_WITH_NUMBER
	case 0x01E5: // PRINT_WITH_NUMBER_NOW
	case 0x02FD: // PRINT_WITH_2_NUMBERS_NOW
	case 0x036D: { // PRINT_WITH_2_NUMBERS_BIG
		char key[17],replacement[17]{};
		readTextLabel(t,key,sizeof key);
		if (op==0x0384) readTextLabel(t,replacement,sizeof replacement);
		const int count=op==0x0308 ? 6 : op==0x0302 || op==0x0303 ? 4 :
		                op==0x02FF ? 3 : op==0x02FD || op==0x036D ? 2 :
		                op>=0x01E3 && op<=0x01E5 ? 1 : 0;
		collectParams(t,count+2);
		if (t.faulted) return 2;
		const bool big=op==0x0217 || op==0x00BA || op==0x01E3 || op==0x036D;
		const bool queued=op==0x0217 || op==0x00BB || op==0x01E4 || op==0x02FF || op==0x0302 || op==0x0308;
		const int ms=m_params[count].i;
		HudMessage msg{};
		msg.set(key,ms>0 ? ms : big ? 4000 : 2000,m_params[count+1].i,count);
		for (int i=0;i<count;++i) msg.numbers[i]=m_params[i].i;
		memcpy(msg.replacement,replacement,sizeof replacement);
		if (!big) {
			msg.remember=m_hud.rememberNext;
			m_hud.rememberNext=true;
		}
		if (queued && (big ? m_hud.big : m_hud.small).active())
			(big ? m_hud.titles : m_hud.subtitles).push(msg);
		else showMessage(big,msg);
		return 0;
	}
	case 0x0108: // DELETE_OBJECT handle
		collectParams(t, 1);
		if (!t.faulted && m_host) {
			entityRemoved(Parent::Object, m_params[0].i);
			m_host->deleteObject(m_params[0].i);
		}
		return 0;
	case 0x03CA: // DOES_OBJECT_EXIST handle
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->doesObjectExist(m_params[0].i));
		return 0;
	case 0x095B: // HAS_OBJECT_BEEN_UPROOTED
	case 0x09FC: { // IS_OBJECT_INTERSECTING_WORLD
		collectParams(t,1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const auto* o=currentObject(h);
		updateCompareFlag(t,o && (op==0x095B ? o->uprooted :
			(o->health && o->collision && !o->removal && (o->area==13 || o->area==m_host->objectArea()) &&
			 (m_host->objectBlocked(h,*o) || m_host->areaOccupied(m_host->objectBox(*o),Sight::Objects|Sight::Buildings,o)))));
		return 0;
	}
	case 0x080A: { // GET_LEVEL_DESIGN_COORDS_FOR_OBJECT
		collectParams(t,2);
		if (t.faulted) return 2;
		const auto* o=currentObject(m_params[0].i);
		// C2dEffect type 8. Transform the numbered DFF marker from the
		// original placement, so an opening gate never moves its own target.
		const int point=m_params[1].i;
		const auto* offset=o && (o->model==-24 || o->model==-25) && unsigned(point)<8 && point!=4 ?
			gatePoints1024[(-24-o->model)*8+point] : nullptr;
		for (int i=0;i<3;++i) {
			m_params[i].f=o ? o->spawn[i] : 0;
			if (offset) for (int j=0;j<3;++j) m_params[i].f+=o->basis[j][i]*offset[j]/1024.f;
		}
		storeParams(t,3);
		return 0;
	}
	case 0x01BB: { // GET_OBJECT_COORDINATES handle -> x y z
		collectParams(t, 1);
		const auto* o = currentObject(m_params[0].i);
		for (int i = 0; i < 3; ++i) m_params[i].f = o ? o->pos[i] : 0;
		storeParams(t, 3);
		return 0;
	}
	case 0x0815: { // SET_OBJECT_COORDINATES_AND_VELOCITY
		collectParams(t, 4);
		if (t.faulted) return 2;
		auto* o = currentObject(m_params[0].i);
		if (!o) return 0;
		for (int i=1; i<=3; ++i) if (!isfinite(m_params[i].f)) return 0;
		contacts::recent.forgetObject(m_params[0].i);
		// Keep the rotation and derive m/s from the script's displacement.
		const float rate = m_objectStep > 0 ? 50.f / m_objectStep : 0.f;
		for (int i=0; i<3; ++i) {
			o->velocity[i] = (m_params[i+1].f - o->pos[i]) * rate;
			o->pos[i] = m_params[i+1].f;
		}
		o->dirty = true;
		return 0;
	}
	case 0x01BC: // SET_OBJECT_COORDINATES handle x y z
		collectParams(t, 4);
		if (m_host) m_host->setObjectPos(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f);
		if (m_host && (m_host->mounted || m_host->linked)) m_host->updateAttachments();
		return 0;
	case 0x0517: // CREATE_LOCKED_PROPERTY_PICKUP
	case 0x0518: // CREATE_FORSALE_PROPERTY_PICKUP
	case 0x0958: // CREATE_SNAPSHOT_PICKUP
	case 0x0959: // CREATE_HORSESHOE_PICKUP
	case 0x095A: // CREATE_OYSTER_PICKUP
	case 0x02E1: // CREATE_MONEY_PICKUP
	case 0x04A6: { // CREATE_PROTECTION_PICKUP
		const bool property = op == 0x0517 || op == 0x0518;
		const bool cash = op == 0x02E1 || op == 0x04A6;
		collectParams(t, cash ? 5 : op == 0x0518 ? 4 : 3);
		char key[9]{};
		if (property && !t.faulted) readTextLabel(t, key, sizeof key);
		if (t.faulted) return 2;
		const auto kind = op == 0x0517 ? Pickups::Locked : op == 0x0518 ? Pickups::Sale :
		                  op == 0x0958 ? Pickups::Snapshot : op == 0x0959 ? Pickups::Horseshoe :
		                  op == 0x095A ? Pickups::Oyster : op == 0x02E1 ? Pickups::Cash : Pickups::Income;
		const int amount = cash || op == 0x0518 ? m_params[3].i : 0;
		int h = 0;
		if (m_host) {
			h = m_host->pickups.create(kind, m_params[0].f, m_params[1].f, m_params[2].f, m_host->objectArea(), amount, key);
			if (h && cash) {
				auto& e = m_host->pickups.extra[h-1-Pickups::Stock];
				e.minute = m_host->pickupMinutes();
				if (kind == Pickups::Cash) e.type = m_params[4].i != 0;
				else {
					e.limit = amount > 0 ? amount : 0;
					e.amount = 0;
					e.rate = m_params[4].i;
				}
			}
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x094A: { // UPDATE_PICKUP_MONEY_PER_DAY
		collectParams(t, 2);
		if (t.faulted) return 2;
		const int h = m_params[0].i;
		const auto* p = m_host ? m_host->pickups.get(h) : nullptr;
		if (p && p->kind == Pickups::Income) {
			m_host->pickups.accrue(h-1, m_host->pickupMinutes());
			m_host->pickups.extra[h-1-Pickups::Stock].rate = m_params[1].i;
		}
		return 0;
	}
	case 0x048C: // IS_ANY_PICKUP_AT_COORDS
	case 0x09DA: // IS_MONEY_PICKUP_AT_COORDS
		collectParams(t, 3);
		if (t.faulted) return 2;
		updateCompareFlag(t, m_host && m_host->pickups.at(m_params[0].f, m_params[1].f, m_params[2].f,
		                  m_host->objectArea(), op == 0x09DA, m_host->pickupMinutes()));
		return 0;
	case 0x065B: // GET_PICKUP_COORDINATES
	case 0x04A5: { // GET_DEAD_CHAR_PICKUP_COORDS
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int h = m_params[0].i;
		float x = 0, y = 0, z = 0;
		if (m_host && op == 0x065B) {
			if (const auto* p = m_host->pickups.get(h)) { x = p->x; y = p->y; z = p->z; }
		} else if (m_host && m_host->getCharPos(h, x, y, z)) z = m_host->getGroundZ(x, y, z) + 0.5f;
		m_params[0].f = x; m_params[1].f = y; m_params[2].f = z;
		storeParams(t, 3);
		return 0;
	}
	case 0x0213: { // CREATE_PICKUP model type x y z -> handle
		collectParams(t, 5);
		const int h = m_host ? m_host->createPickup(m_params[0].i, m_params[1].i, m_params[2].f, m_params[3].f, m_params[4].f, 0) : 0;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x032B: { // CREATE_PICKUP_WITH_AMMO model type ammo x y z -> handle
		collectParams(t, 6);
		const int h = m_host ? m_host->createPickup(m_params[0].i, m_params[1].i, m_params[3].f, m_params[4].f, m_params[5].f, m_params[2].i) : 0;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x0214: // HAS_PICKUP_BEEN_COLLECTED handle
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->hasPickupCollected(m_params[0].i));
		return 0;
	case 0x0215: // REMOVE_PICKUP handle
		collectParams(t, 1);
		if (m_host) m_host->removePickup(m_params[0].i);
		return 0;
	case 0x06D5: { // CREATE_CHECKPOINT type x y z nextX nextY nextZ radius -> handle
		collectParams(t, 8);
		const int h = m_host ? m_host->createCheckpoint(m_params[0].i, m_params[1].f, m_params[2].f, m_params[3].f,
		                                             m_params[4].f, m_params[5].f, m_params[6].f, m_params[7].f) : 0;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x07F3: // SET_CHECKPOINT_COORDS
		collectParams(t,4);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f) && isfinite(m_params[2].f) && isfinite(m_params[3].f))
			m_host->moveCheckpoint(m_params[0].i,m_params[1].f,m_params[2].f,m_params[3].f);
		return 0;
	case 0x0996: // SET_CHECKPOINT_HEADING
		collectParams(t,2);
		if (t.faulted) return 2;
		if (m_host && isfinite(m_params[1].f)) m_host->setCheckpointHeading(m_params[0].i,m_params[1].f);
		return 0;
	case 0x06D6: // DELETE_CHECKPOINT
		collectParams(t, 1);
		if (m_host) m_host->deleteCheckpoint(m_params[0].i);
		return 0;
	case 0x03BC: { // ADD_SPHERE x y z radius -> handle
		collectParams(t, 4);
		const int h = m_host ? m_host->addSphere(m_params[0].f, m_params[1].f, m_params[2].f, m_params[3].f) : 0;
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x03BD: // REMOVE_SPHERE handle
		collectParams(t, 1);
		if (m_host) m_host->removeSphere(m_params[0].i);
		return 0;
	case 0x02CE: // GET_GROUND_Z_FOR_3D_COORD x y z -> gz
		collectParams(t, 3);
		storeGlobalOrLocalFloat(m_host ? m_host->getGroundZ(m_params[0].f, m_params[1].f, m_params[2].f) : m_params[2].f);
		return 0;
	case 0x0629: // SET_INT_STAT stat val
		collectParams(t, 2);
		if (m_host) m_host->setIntStat(m_params[0].i, m_params[1].i);
		return 0;
	case 0x062A: // SET_FLOAT_STAT stat val
		collectParams(t, 2);
		if (m_host) m_host->setFloatStat(m_params[0].i, m_params[1].f);
		return 0;
	case 0x042E: // REGISTER_FASTEST_TIME
	case 0x0582: { // REGISTER_BEST_POSITION
		collectParams(t,2);
		if (t.faulted) return 2;
		const int id=m_params[0].i, value=m_params[1].i;
		if (!m_host || id<0 || id>342 || value<=0) return 0;
		// Zero denotes an unset record. 8-Track and BMX times use float stats.
		if (id==48 || id==49) {
			const float old=m_host->getFloatStat(id);
			if (old<=0 || value<old) m_host->setFloatStat(id,(float)value);
		} else {
			const int old=m_host->getIntStat(id);
			if (old<=0 || value<old) m_host->setIntStat(id,value);
		}
		return 0;
	}
	case 0x0595: { // REGISTER_ODDJOB_MISSION_PASSED
		memcpy(m_lastOddJob,t.name,sizeof m_lastOddJob);
		constexpr int passed = 147;
		if (m_host) m_host->setIntStat(passed,(int32_t)((uint32_t)m_host->getIntStat(passed)+1u));
		return 0;
	}
	case 0x0998: { // AWARD_PLAYER_MISSION_RESPECT
		collectParams(t,1);
		if (t.faulted) return 2;
		if (m_host) {
			constexpr int respect = 224;
			const int old=m_host->getIntStat(respect);
			const int value=(int32_t)((uint32_t)old+(uint32_t)m_params[0].i);
			m_host->setIntStat(respect,value);
			m_hud.stat(respect,(float)value-old);
		}
		return 0;
	}
	case 0x0317: { // REGISTER_MISSION_GIVEN
		constexpr int STAT_MISSION_ATTEMPTS = 146;
		if (m_host) m_host->setIntStat(STAT_MISSION_ATTEMPTS,
		    (int32_t)((uint32_t)m_host->getIntStat(STAT_MISSION_ATTEMPTS) + 1u));
		return 0;
	}
	case 0x0623: // INCREMENT_INT_STAT
	case 0x0A10: // INCREMENT_INT_STAT_NO_MESSAGE
	case 0x0625: // DECREMENT_INT_STAT
	case 0x0627: { // REGISTER_INT_STAT (best result)
		collectParams(t, 2);
		if (!m_host || t.faulted) return 0;
		const int id = m_params[0].i, value = m_params[1].i, old = m_host->getIntStat(id);
		if (op == 0x0627) {
			if (value > old) m_host->setIntStat(id, value);
		} else {
			const uint32_t delta = op == 0x0625 ? 0u - (uint32_t)value : (uint32_t)value;
			m_host->setIntStat(id, (int32_t)((uint32_t)old + delta));
			if (op != 0x0A10) m_hud.stat(id, (float)m_host->getIntStat(id) - old);
		}
		return 0;
	}
	case 0x0624: // INCREMENT_FLOAT_STAT
	case 0x0A1F: // INCREMENT_FLOAT_STAT_NO_MESSAGE
	case 0x0626: // DECREMENT_FLOAT_STAT
	case 0x0628: { // REGISTER_FLOAT_STAT (best result)
		collectParams(t, 2);
		if (!m_host || t.faulted) return 0;
		const int id = m_params[0].i;
		const float value = m_params[1].f, old = m_host->getFloatStat(id);
		if (op == 0x0628) {
			if (value > old) m_host->setFloatStat(id, value);
		} else {
			m_host->setFloatStat(id, op == 0x0626 ? old - value : old + value);
			if (op != 0x0A1F) m_hud.stat(id, m_host->getFloatStat(id) - old);
		}
		return 0;
	}
	case 0x0652: // GET_INT_STAT stat -> val
		collectParams(t, 1);
		storeGlobalOrLocalInt(m_host ? m_host->getIntStat(m_params[0].i) : 0);
		return 0;
	case 0x0653: // GET_FLOAT_STAT stat -> val
		collectParams(t, 1);
		storeGlobalOrLocalFloat(m_host ? m_host->getFloatStat(m_params[0].i) : 0.0f);
		return 0;
	case 0x075D: { // LOAD_PRICES
		char name[9];
		readTextLabel(t,name,sizeof name);
		if (t.faulted) return 2;
		m_prices=nullptr;
		for (const auto& section:priceSections)
			if (eqNoCase(name,section.name)) { m_prices=&section; break; }
		return 0;
	}
	case 0x08C8: // ADD_PRICE_MODIFIER
	case 0x08C9: { // REMOVE_PRICE_MODIFIER
		collectParams(t,op==0x08C8 ? 2 : 1);
		if (t.faulted) return 2;
		const uint32_t id=m_params[0].u;
		if (!id || (op==0x08C8 && m_params[1].i<0)) return 0;
		PriceOverride* freeSlot=nullptr;
		for (auto& change:m_pricesChanged) {
			if (change.id==id) {
				if (op==0x08C9) change={};
				else change.price=m_params[1].i;
				return 0;
			}
			if (!change.id && !freeSlot) freeSlot=&change;
		}
		if (op==0x08C8 && freeSlot) for (const auto& item:shopItems)
			if (item.id==id) { *freeSlot={id,m_params[1].i}; break; }
		return 0;
	}
	case 0x075E: // LOAD_SHOP
	case 0x087C: { // CLEAR_LOADED_SHOP
		char name[9]{};
		if (op==0x075E) readTextLabel(t,name,sizeof name);
		else m_prices=nullptr;
		if (t.faulted) return 2;
		// Online interior scripts use the same selection. Keep the original
		// case for GET_LOADED_SHOP even though stock lookup ignores it.
		selectShop(name);
		return 0;
	}
	case 0x075F: // GET_NUMBER_OF_ITEMS_IN_SHOP
		storeGlobalOrLocalInt(m_shop ? m_shop->count : 0);
		return 0;
	case 0x0760: { // GET_ITEM_IN_SHOP
		collectParams(t,1);
		if (t.faulted) return 2;
		const unsigned i=m_params[0].u;
		const auto* item=stockAt(m_shop,i);
		storeGlobalOrLocalInt(item ? int32_t(item->id) : -1);
		return 0;
	}
	case 0x0942: { // HAS_PLAYER_BOUGHT_ITEM
		collectParams(t,1);
		if (t.faulted) return 2;
		bool bought=false;
		for (unsigned i=0;i<sizeof shopItems/sizeof *shopItems;++i)
			if (shopItems[i].id==m_params[0].u && (m_bought[i>>3]&(1u<<(i&7)))) { bought=true; break; }
		updateCompareFlag(t,bought);
		return 0;
	}
	case 0x0761: // GET_PRICE_OF_ITEM
	case 0x078C: // GET_NAME_OF_ITEM
	case 0x0790: // BUY_ITEM
	case 0x0783: { // GET_SHOPPING_EXTRA_INFO
		collectParams(t,op==0x0783 ? 2 : 1);
		if (t.faulted) return 2;
		const auto* item=shopItem(m_params[0].u);
		if (op==0x078C) {
			if (auto* dst=varPtr(t,8)) {
				if (item) memcpy(dst,item->label,8);
				else memset(dst,0,8);
			}
		} else if (op==0x0790) {
			if (item) buyItem(*item);
		} else if (op==0x0761) storeGlobalOrLocalInt(item ? priceOf(*item) : 0);
		else {
			const int flag=m_params[1].i;
			int value=0;
			// CShopping::GetExtraInfo reads the two ItemPrice union fields.
			// Unused fields are zero. Meal calories belong to the stat modifiers.
			if (item && (flag==0 || flag==1)) switch (item->kind) {
			case ShopItem::Wear: case ShopItem::Hair:
				value=flag ? item->extra : int32_t(item->model);
				break;
			case ShopItem::Tattoo:
				value=flag ? int32_t(item->model) : item->extra;
				break;
			case ShopItem::Inventory: case ShopItem::Armour:
				if (!flag) value=item->extra;
				break;
			default: break;
			}
			storeGlobalOrLocalInt(value);
		}
		return t.faulted ? 2 : 0;
	}
	case 0x07B0: // GET_LOADED_SHOP
		if (auto* dst=varPtr(t,8)) memcpy(dst,m_shopName,8);
		return t.faulted ? 2 : 0;
	case 0x08D4: case 0x0964: { // CREATE_MENU / CREATE_MENU_GRID
		char header[9];
		readTextLabel(t,header,sizeof header);
		collectParams(t,7);
		if (t.faulted) return 2;
		auto* p=createPanel();
		if (p) {
			memcpy(p->header,header,sizeof header);
			p->x=int(fmaxf(0,fminf(640,m_params[0].f)));
			p->y=int(fmaxf(0,fminf(480,m_params[1].f)));
			p->width=int(fmaxf(80,fminf(640,m_params[2].f)));
			p->count=m_params[3].i<1 ? 1 : m_params[3].i>ScriptMenu::Columns ? ScriptMenu::Columns : m_params[3].i;
			p->interactive=m_params[4].i!=0;
			p->background=m_params[5].i!=0;
			p->alignment=m_params[6].u<=2 ? m_params[6].u : 0;
			p->grid=op==0x0964;
			if (p->grid) p->selected=0;
		}
		storeGlobalOrLocalInt(p ? p->handle : -1);
		return 0;
	}
	case 0x08D7: case 0x08D8: case 0x08DA: { // selected row, accepted row, deletion
		collectParams(t,1);
		if (t.faulted) return 2;
		auto* p=findPanel(m_params[0].i);
		if (op==0x08DA) deletePanel(p);
		else storeGlobalOrLocalInt(!p ? -1 : op==0x08D7 ? p->selected : p->accepted);
		return 0;
	}
	case 0x08DB: { // SET_MENU_COLUMN
		collectParams(t,2);
		if (t.faulted) return 2;
		auto* p=findPanel(m_params[0].i);
		const unsigned col=m_params[1].u;
		char keys[ScriptMenu::Rows+1][9];
		for (auto& key:keys) readTextLabel(t,key,sizeof key);
		if (t.faulted) return 2;
		if (p && !p->grid && col<p->count) {
			auto& c=p->columns[col];
			memcpy(c.title,keys[0],9);
			for (int i=0; i<ScriptMenu::Rows; ++i) {
				c.cells[i]={};
				memcpy(c.cells[i].key,keys[i+1],9);
			}
			p->refresh();
		}
		return 0;
	}
	case 0x08EE: case 0x08EF: { // numbered menu items
		collectParams(t,3);
		if (t.faulted) return 2;
		auto* p=findPanel(m_params[0].i);
		const unsigned col=m_params[1].u,row=m_params[2].u;
		ScriptMenu::Cell cell{};
		readTextLabel(t,cell.key,sizeof cell.key);
		cell.count=op==0x08EE ? 1 : 2;
		collectParams(t,cell.count);
		if (t.faulted) return 2;
		if (p && !p->grid && col<p->count && row<ScriptMenu::Rows) {
			for (int i=0; i<cell.count; ++i) cell.numbers[i]=m_params[i].i;
			p->columns[col].cells[row]=cell;
			p->refresh();
		}
		return 0;
	}
	case 0x08D6: case 0x09DB: // column orientation / width
	case 0x08D9: case 0x090E: case 0x0A23: // enable / select / highlight row
	case 0x0A22: { // CHANGE_CAR_COLOUR_FROM_MENU
		collectParams(t,op==0x090E ? 2 : op==0x0A22 ? 4 : 3);
		if (t.faulted) return 2;
		auto* p=findPanel(m_params[0].i);
		if (!p) return 0;
		const int i=m_params[1].i;
		if (op==0x090E) {
			if (p->enabled(i)) p->selected=i;
			return 0;
		}
		const int v=m_params[2].i;
		if (op==0x0A22) {
			const int colour=m_params[3].i;
			if (m_host && p->grid && p->enabled(colour) && (v==0 || v==1))
				m_host->changeCarColour(i,v==0 ? colour : -1,v==1 ? colour : -1);
		} else if (op==0x08D6 || op==0x09DB) {
			if (unsigned(i)<p->count) {
				if (op==0x08D6 && unsigned(v)<=2) p->columns[i].align=v;
				if (op==0x09DB) p->columns[i].width=v<0 ? 0 : v>640 ? 640 : v;
			}
		} else if (p->valid(i)) {
			const auto bit=uint64_t(1)<<(i&63);
			auto& mask=op==0x08D9 ? (i<64 ? p->disabled : p->disabledHigh)
			                       : (i<64 ? p->highlight : p->highlightHigh);
			if (op==0x08D9 ? !v : v!=0) mask|=bit;
			else mask&=~bit;
			if (op==0x08D9) p->refresh();
		}
		return 0;
	}
	case 0x075C: // DOES_BLIP_EXIST handle
		collectParams(t, 1);
		updateCompareFlag(t, m_host && m_host->doesBlipExist(m_params[0].i));
		return 0;

	// --- Streamed Scripts (script.img) --------------------------------------
	case 0x08A9: // STREAM_SCRIPT id
	case 0x08AA: // STREAM_SCRIPT_INTERNAL id
		collectParams(t, 1);
		if (t.faulted) return 2;
		loadStreamedScript(m_params[0].i);
		return 0;
	case 0x08AB: // HAS_STREAMED_SCRIPT_LOADED id
		collectParams(t, 1);
		updateCompareFlag(t, isStreamedScriptLoaded(m_params[0].i));
		return 0;
	case 0x074F: // IS_CHAR_RESPONDING_TO_EVENT
	case 0x080E: { // GET_CHAR_HIGHEST_PRIORITY_EVENT
		collectParams(t,op == 0x074F ? 2 : 1);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		const int event=m_host && m_host->doesCharExist(h) && !m_host->isCharDead(h) ? m_host->charEvent(h) : -1;
		if (op == 0x074F) updateCompareFlag(t,event >= 0 && (m_params[1].i == -1 || event == m_params[1].i));
		else storeGlobalOrLocalInt(event);
		return 0;
	}
	case 0x08A0: // TASK_USE_CLOSEST_MAP_ATTRACTOR
	case 0x091C: { // GET_USER_OF_CLOSEST_MAP_ATTRACTOR
		const bool use=op == 0x08A0;
		collectParams(t,use ? 6 : 5);
		if (t.faulted) return 2;
		Task task{};
		task.op=op;
		const auto* xyz=m_params+(use ? 3 : 0);
		task.point={xyz[0].f,xyz[1].f,xyz[2].f,m_params[use ? 1 : 3].f,m_params[use ? 2 : 4].i,{}};
		readTextLabel(t,task.point.name,sizeof task.point.name);
		if (t.faulted) return 2;
		if (use) submit(t,m_params[0].i,task);
		else storeGlobalOrLocalInt(mapUser(task.point,0));
		return 0;
	}
	case 0x09C5: { // IS_CHAR_USING_MAP_ATTRACTOR
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,usingMapAttractor(m_params[0].i));
		return 0;
	}
	case 0x0A0A: { // ENABLE_DISABLED_ATTRACTORS_ON_OBJECT
		collectParams(t,2);
		if (t.faulted) return 2;
		const int h=m_params[0].i;
		if (auto* o=m_host ? m_host->objects.get(h) : nullptr) {
			o->attractorsDisabled=!m_params[1].i;
			if (o->attractorsDisabled)
				for (auto& a : m_spots) if (a.object == h) clearSpot(a);
		}
		return 0;
	}
	case 0x0A46: // SWITCH_OBJECT_BRAINS
		collectParams(t,2);
		if (t.faulted) return 2;
		for (int i=0; i<events.brainCount; ++i) {
			auto& b=events.brains[i];
			if (b.object && b.group == m_params[0].i) b.disabled=!m_params[1].i;
		}
		return 0;
	case 0x0977: { // IS_OBJECT_WITHIN_BRAIN_ACTIVATION_RANGE
		collectParams(t,1);
		if (t.faulted) return 2;
		const auto* o=m_host ? m_host->objects.get(m_params[0].i) : nullptr;
		bool near=false;
		if (o && o->visible && o->health && (o->area == 13 || o->area == m_host->objectArea())) {
			float x,y,z;
			m_host->getPlayerPos(x,y,z);
			x-=o->pos[0]; y-=o->pos[1]; z-=o->pos[2];
			const float d=x*x+y*y+z*z;
			for (int i=0; i<events.brainCount; ++i) {
				const auto& b=events.brains[i];
				if (b.object && !b.disabled && b.model == o->model && d <= b.radius*b.radius) near=true;
			}
		}
		updateCompareFlag(t,near);
		return 0;
	}
	case 0x061D: { // ADD_ATTRACTOR
		collectParams(t, 6);
		if (t.faulted) return 2;
		int h = 0;
		for (int i=0;i<5;++i) if (!isfinite(m_params[i].f)) { storeGlobalOrLocalInt(0); return 0; }
		auto* s=sequence(m_params[5].i);
		if (m_params[5].i>0 && (!s || !s->closed)) { storeGlobalOrLocalInt(0); return 0; }
		for (auto& a : m_spots) {
			if (a.used) continue;
			a = {};
			a.used = true;
			a.area = m_host ? m_host->objectArea() : 0;
			a.x = m_params[0].f; a.y = m_params[1].f; a.z = m_params[2].f;
			if (m_host && a.z<-100.f) {
				float x,y,z;
				m_host->getPlayerPos(x,y,z);
				a.z=m_host->getGroundZ(a.x,a.y,z);
			}
			a.heading=fmodf(m_params[3].f,360.f);
			if (a.heading<0) a.heading+=360.f;
			// FOODBRAINS passes 360 in parameter five. It is not a distance.
			a.radius=1.f;
			if (s && s->closed) { a.seq = s; ++s->parents; }
			h = (int)(&a-m_spots)+1;
			break;
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x061E: // CLEAR_ATTRACTOR
	case 0x0680: // ADD_PEDTYPE_AS_ATTRACTOR_USER
		collectParams(t, op == 0x061E ? 1 : 2);
		if (t.faulted) return 2;
		if (auto* a = spot(m_params[0].i)) {
			if (op == 0x061E) clearSpot(*a);
			else if (m_params[1].u < 32) a->types |= 1u << m_params[1].u;
		}
		return 0;
	case 0x0621: { // CREATE_CHAR_AT_ATTRACTOR
		collectParams(t, 4);
		if (t.faulted) return 2;
		auto* a = spot(m_params[2].i);
		const int command=m_params[3].i;
		uint8_t first=0;
		bool activity=false;
		if (a && command>0) {
			if (a->seq) {
				while (first<a->seq->count && a->seq->tasks[first].op!=command) ++first;
				if (first==a->seq->count) a=nullptr;
			} else if (command==0x05C7 || command==0x06B0) activity=true;
			else a=nullptr;
		}
		int actor = 0;
		const unsigned type = m_params[0].u;
		if (m_host && a && !a->actor && a->area == m_host->objectArea() &&
		    (!a->types || (type < 32 && (a->types & (1u << type))))) {
			actor = m_host->createChar(type, m_params[1].i, a->x, a->y, a->z);
			if (actor>0 && useAttractor(actor,*a,true)) {
				a->first=first;
				if (activity) { a->action=command; a->duration=-1; }
				m_host->setCharHeading(actor,a->heading);
			} else {
				if (actor>0) m_host->deleteChar(actor);
				actor=0;
			}
		}
		storeGlobalOrLocalInt(actor);
		return 0;
	}
	case 0x0642: { // IS_CHAR_AT_SCRIPTED_ATTRACTOR
		collectParams(t, 2);
		const auto* a = spot(m_params[1].i);
		if (t.faulted) return 2;
		updateCompareFlag(t, a && atSpot(m_params[0].i,*a));
		return 0;
	}
	case 0x07D3: // REGISTER_SCRIPT_BRAIN_FOR_CODE_USE
	case 0x0884: { // REGISTER_ATTRACTOR_SCRIPT_BRAIN_FOR_CODE_USE
		collectParams(t,1);
		char key[17]{};
		if (!t.faulted) readTextLabel(t,key,sizeof key);
		if (!t.faulted) events.registerName(m_params[0].i,key,op == 0x0884);
		return t.faulted ? 2 : 0;
	}
	case 0x0928: // ALLOCATE_STREAMED_SCRIPT_TO_RANDOM_PED
	case 0x0929: // ALLOCATE_STREAMED_SCRIPT_TO_OBJECT
		collectParams(t,op == 0x0929 ? 5 : 3);
		if (t.faulted) return 2;
		events.allocate(m_params[0].i,m_params[1].i,m_params[2].i,op == 0x0929,
		                op == 0x0929 ? m_params[3].f : 25.f, op == 0x0929 ? m_params[4].i : -1);
		return 0;
	case 0x04F8: // ADD_SET_PIECE
	case 0x0814: { // ADD_STUNT_JUMP
		const bool jump = op == 0x0814;
		collectParams(t,jump ? 16 : 13);
		if (t.faulted) return 2;
		float coords[15];
		for (int i = 0; i < (jump ? 15 : 12); ++i) coords[i] = m_params[i+!jump].f;
		events.add(jump,m_params[jump ? 15 : 0].i,coords);
		return 0;
	}
	case 0x090F: // MARK_STREAMED_SCRIPT_AS_NO_LONGER_NEEDED id
	case 0x0910: // REMOVE_STREAMED_SCRIPT id
		collectParams(t, 1);
		if (t.faulted) return 2;
		unloadStreamedScript(m_params[0].i);
		return 0;
	case 0x0913: { // START_NEW_STREAMED_SCRIPT id [varargs...] 0x00
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int idx = startStreamedScript(m_params[0].i);
		if (idx >= 0) readNewThreadParams(t, m_threads[idx]);
		else { Thread dummy{}; readNewThreadParams(t, dummy); }
		return 0;
	}
	case 0x0914: // REGISTER_STREAMED_SCRIPT_INTERNAL id
		collectParams(t, 1);
		return 0;
	case 0x0926: { // GET_NUMBER_OF_INSTANCES_OF_STREAMED_SCRIPT id -> count
		collectParams(t, 1);
		const int slot = findStreamSlot(m_params[0].i);
		int cnt = 0;
		if (slot >= 0)
			for (const Thread& th : m_threads) if (th.active && th.streamSlot == slot) cnt++;
		storeGlobalOrLocalInt(cnt);
		return 0;
	}
	case 0x0619: { // SET_CHAR_COLLISION
		collectParams(t, 2);
		if (t.faulted) return 2;
		const int actor=m_params[0].i;
		if (!m_host || !m_host->doesCharExist(actor)) return 0;
		auto* c=actor==1 ? &m_rules.playerCombat : m_host->actorCombat(actor);
		if (c) {
			c->noCollision=!m_params[1].i;
			if (c->noCollision) contacts::recent.forget(m_host->contactSlot(Parent::Char,actor));
		}
		return 0;
	}
	case 0x0395: { // CWorld::ClearCarsFromArea / ClearPedsFromArea
		collectParams(t, 5);
		if (t.faulted) return 2;
		const FireRegion region{m_params[0].f,m_params[1].f,m_params[2].f,m_params[3].f,0,0,true};
		if (!m_host || !isfinite(region.x) || !isfinite(region.y) || !isfinite(region.z) ||
		    !isfinite(region.a) || region.a < 0) return 0;
		m_host->clearAmbient(region);
		if (m_params[4].i) {
			const int area = m_host->getArea();
			for (auto& p : effects.puffs)
				if (p.life && p.area == area && region.contains(p.sprite.x,p.sprite.y,p.sprite.z)) p = {};
			// Stop local emitters without invalidating their SCM handles.
			for (auto& s : effects.slots)
				if (s.playing && s.kind != WorldEffects::Fire && s.area == area &&
				    region.contains(s.x,s.y,s.z)) s.playing = false;
		}
		return 0;
	}
	case 0x0581: // DISPLAY_RADAR
	case 0x0826: // DISPLAY_HUD
	case 0x09B9: // DISPLAY_CAR_NAMES
	case 0x09BA: // DISPLAY_ZONE_NAMES
		collectParams(t, 1);
		if (t.faulted) return 2;
		if (op == 0x0581) m_visibility.radar = m_params[0].i != 0;
		else if (op == 0x0826) m_visibility.hud = m_params[0].i != 0;
		else if (op == 0x09B9) m_visibility.cars = m_params[0].i != 0;
		else m_visibility.zones = m_params[0].i != 0;
		return 0;
	case 0x087A: // IS_GANG_WAR_GOING_ON
	case 0x0A03: // IS_GANG_WAR_FIGHTING_GOING_ON
		updateCompareFlag(t,canStartGangWar() && (op==0x087A ? m_rules.war.active() :
		                  m_rules.war.local.phase==GangWar::Fighting));
		return 0;
	case 0x08B3: // SET_ZONE_FOR_GANG_WARS_TRAINING
	case 0x090C: { // SET_SPECIFIC_ZONE_TO_TRIGGER_GANG_WAR
		char label[9]{};
		readTextLabel(t,label,sizeof label);
		if (t.faulted) return 2;
		auto& war=m_rules.war;
		if (op==0x08B3) memcpy(war.trainingZone,label,sizeof label);
		else if (*label && m_host) war.allow(m_host->gangZoneIndex(label));
		// Re-evaluate only when a restriction changes, never on every tick.
		if (war.local.casualties && !gangZoneAllowed(war.local.label)) war.local={};
		return 0;
	}
	case 0x090D: // CLEAR_SPECIFIC_ZONES_TO_TRIGGER_GANG_WAR
		memset(m_rules.war.allowed,0,sizeof m_rules.war.allowed);
		m_rules.war.count=0;
		m_rules.war.trainingZone[0]=0;
		return 0;
	case 0x08AC: // SET_GANG_WARS_TRAINING_MISSION
	case 0x08EA: // SET_CREATE_RANDOM_GANG_MEMBERS
	case 0x0983: // SET_ONLY_CREATE_GANG_MEMBERS
	case 0x0879: // SET_GANG_WARS_ACTIVE
	case 0x08A3: // CAN_TRIGGER_GANG_WAR_WHEN_ON_A_MISSION
	case 0x096A: // SWITCH_POLICE_HELIS
	case 0x09E6: // ENABLE_BURGLARY_HOUSES
		collectParams(t,1);
		if (t.faulted) return 2;
		if (op==0x08AC) m_rules.war.training=m_params[0].i!=0;
		if (op==0x08EA) m_rules.war.random=m_params[0].i!=0;
		if (op==0x0983) m_rules.war.only=m_params[0].i!=0;
		if (op==0x0879) enableGangWars(m_params[0].i!=0);
		if (op==0x08A3) m_rules.missionGangWars=m_params[0].i!=0;
		if ((op==0x0879 || op==0x08A3) && !canStartGangWar()) m_rules.war.local={};
		if (op==0x096A) m_rules.policeHelis=m_params[0].i!=0;
		if (op==0x09E6) m_rules.burglary=m_params[0].i!=0;
		return 0;
	case 0x03EF: // MAKE_PLAYER_SAFE_FOR_CUTSCENE player
	case 0x0997: // SET_MISSION_RESPECT_TOTAL n
	case 0x042C: // SET_TOTAL_NUMBER_OF_MISSIONS n
	case 0x02ED: // SET_COLLECTABLE1_TOTAL n
		collectParams(t, 1);
		return 0;

	// --- Camera, Fade, Cutscenes, Text & Blips ------------------------------
	case 0x04ED: // REQUEST_ANIMATION
	case 0x04EE: // HAS_ANIMATION_LOADED
	case 0x04EF: { // REMOVE_ANIMATION
		char name[32];
		readTextLabel(t, name, sizeof name);
		if (t.faulted) return 2;
		if (op == 0x04EE) updateCompareFlag(t, m_host && m_host->animationLoaded(name));
		else if (m_host && op == 0x04ED) m_host->requestAnimation(name);
		else if (m_host) m_host->removeAnimation(name);
		return 0;
	}
	case 0x0749: // CLEAR_GROUP_DECISION_MAKER_EVENT_RESPONSE
	case 0x074A: // ADD_GROUP_DECISION_MAKER_EVENT_RESPONSE
	case 0x0708: // CLEAR_CHAR_DECISION_MAKER_EVENT_RESPONSE
	case 0x0709: { // ADD_CHAR_DECISION_MAKER_EVENT_RESPONSE
		const bool clear = op == 0x0708 || op == 0x0749;
		collectParams(t, clear ? 2 : 9);
		if (t.faulted) return 2;
		const int handle = m_params[0].i, event = m_params[1].i;
		Reaction reaction{};
		if (handle > 65535 || !decisionReaction(handle, reaction, op == 0x0749 || op == 0x074A) || (unsigned)event > 255) return 0;
		Response* slot = nullptr;
		for (auto& r : m_responses) {
			if (r.handle == handle && r.event == event && (clear || !r.task)) r = {};
			if (!r.handle && !slot) slot = &r;
		}
		if (clear && event<96) {
			for (auto& d:m_decisions)
				if (d.handle==handle) d.cleared[event/32] |= 1u<<(event%32);
			return 0;
		}
		if (!slot) return 0;
		slot->handle = handle;
		slot->event = event;
		// An empty entry suppresses the native default until a task is added.
		if (clear) return 0;
		slot->task = m_params[2].i;
		slot->modes = (m_params[7].i ? 1 : 0) | (m_params[8].i ? 2 : 0);
		for (int i = 0; i < 4; ++i) {
			const float w = m_params[3 + i].f;
			slot->weights[i] = !(w > 0) ? 0 : w >= 255 ? 255 : (uint8_t)(w + 0.5f);
		}
		return 0;
	}
	case 0x06AE: // LOAD_GROUP_DECISION_MAKER
	case 0x07E6: // COPY_GROUP_DECISION_MAKER
	case 0x0978: // COPY_SHARED_CHAR_DECISION_MAKER
	case 0x060A: // LOAD_CHAR_DECISION_MAKER
	case 0x07E5: { // COPY_CHAR_DECISION_MAKER
		collectParams(t, 1);
		if (t.faulted) return 2;
		const int src = m_params[0].i;
		Reaction reaction{};
		bool valid = false;
		const bool group = op == 0x06AE || op == 0x07E6;
		const bool copy = op == 0x0978 || op == 0x07E5 || op == 0x07E6;
		if (copy && src==-1 && !group) valid=true; // default mission pedestrian
		else if (copy) valid = decisionReaction(src, reaction, group);
		else if (src >= 0 && src <= 5) {
			// Empty, normal, tough, weak, steal and mission.
			static constexpr Reaction types[] = { Reaction::Passive, Reaction::Normal, Reaction::Tough,
			                                      Reaction::Weak, Reaction::Normal, Reaction::Normal };
			reaction = types[src];
			valid = true;
		}
		int handle = 0;
		if (!valid) { storeGlobalOrLocalInt(0); return 0; }
		for (auto& d : m_decisions) {
			if (d.handle) continue;
			Reaction reactionScratch{};
			do { ++m_nextDecision; } while (!m_nextDecision || decisionReaction(m_nextDecision, reactionScratch) ||
			                            groupReaction(m_nextDecision, reactionScratch));
			if (copy && !copyResponses(src, m_nextDecision)) break;
			handle = m_nextDecision;
			const int profile=copy ? (src==-1 ? 8 : decisionProfile(src)) : src ? src+7 : 6;
			d = {handle, reaction, group, (uint8_t)profile};
			if (copy) for (const auto& original:m_decisions)
				if (original.handle==src) memcpy(d.cleared,original.cleared,sizeof(d.cleared));
			break;
		}
		storeGlobalOrLocalInt(handle);
		return 0;
	}
	case 0x06AD: { // SET_GROUP_DECISION_MAKER
		collectParams(t,2);
		if (t.faulted) return 2;
		auto* g = m_groups.find(m_params[0].i);
		Reaction reaction{};
		if (g && groupReaction(m_params[1].i,reaction)) g->decision = m_params[1].i;
		return 0;
	}
	case 0x060B: { // SET_CHAR_DECISION_MAKER
		collectParams(t, 2);
		if (t.faulted) return 2;
		Reaction reaction{};
		if (m_host && m_params[1].i==-1)
			m_host->setCharReaction(m_params[0].i,0,Reaction::Normal);
		else if (m_host && decisionReaction(m_params[1].i, reaction))
			m_host->setCharReaction(m_params[0].i, m_params[1].i, reaction);
		return 0;
	}
	case 0x065C: // REMOVE_DECISION_MAKER
		collectParams(t, 1);
		if (t.faulted) return 2;
		for (auto& r : m_responses) if (r.handle == m_params[0].i) r = {};
		for (auto& g : m_groups.entries) if (g.decision == m_params[0].i) g.decision = 0;
		for (auto& d : m_decisions) if (d.handle == m_params[0].i) d = {};
		return 0;
	case 0x09F2: { // DOES_DECISION_MAKER_EXIST
		collectParams(t, 1);
		Reaction reaction{};
		updateCompareFlag(t, decisionReaction(m_params[0].i, reaction) || groupReaction(m_params[0].i,reaction));
		return 0;
	}
	case 0x0950: // SET_UP_SKIP
	case 0x09AF: // SET_UP_SKIP_AFTER_MISSION
	case 0x09E0: // SET_UP_SKIP_FOR_SPECIFIC_VEHICLE
	case 0x0A35: { // SET_UP_SKIP_FOR_VEHICLE_FINISHED_BY_SCRIPT
		const bool specific=op==0x09E0 || op==0x0A35;
		collectParams(t,specific ? 5 : 4);
		if (t.faulted) return 2;
		clearTrip();
		for (int i=0;i<4;++i) if (!isfinite(m_params[i].f)) return 0;
		const int car=specific ? m_params[4].i : 0;
		if (specific && (car<=0 || !m_host || !m_host->doesCarExist(car))) return 0;
		const float x=m_params[0].f,y=m_params[1].f,z=m_params[2].f;
		if (fabsf(x)>10000 || fabsf(y)>10000 || fabsf(z)>10000) return 0;
		m_trip={TripSkip::Offered,op==0x09AF,op==0x0A35,false,car,x,y,z,m_params[3].f};
		return 0;
	}
	case 0x0951: // CLEAR_SKIP
		clearTrip();
		return 0;
	case 0x0A36: { // IS_SKIP_WAITING_FOR_SCRIPT_TO_FADE_IN consumes readiness once
		const bool waiting=m_trip.phase==TripSkip::Waiting;
		if (waiting) m_trip={};
		updateCompareFlag(t,waiting);
		return 0;
	}
	case 0x0169: { // SET_FADING_COLOUR
		collectParams(t, 3);
		if (t.faulted) return 2;
		m_fade.r = byte(m_params[0].i);
		m_fade.g = byte(m_params[1].i);
		m_fade.b = byte(m_params[2].i);
		return 0;
	}
	case 0x016A: // DO_FADE ms dir
		collectParams(t, 2);
		if (t.faulted) return 2;
		if (tripBusy() || m_trip.phase==TripSkip::Revealing) m_trip={};
		m_fade.begin(m_params[0].i>0 && m_params[1].i!=2 ? (uint32_t)m_params[0].i : 0,
		             m_params[1].i==0 ? 31 : 0);
		return 0;
	case 0x016B: // GET_FADING_STATUS
		updateCompareFlag(t, m_fade.active());
		return 0;
	case 0x0158: // POINT_CAMERA_AT_CAR
	case 0x0159: // POINT_CAMERA_AT_CHAR
	case 0x0944: { // SET_CAMERA_IN_FRONT_OF_CHAR
		const bool front = op == 0x0944;
		collectParams(t, front ? 1 : 3);
		CameraRig rig;
		rig.aim = op == 0x0158 ? Parent::Car : Parent::Char;
		rig.target = m_params[0].i;
		// Fixed mode uses the position staged by 015F. Other modes use
		// a local chase offset until individual PC modes are available.
		if (front || !m_camera.positioned || m_params[1].i != 15) {
			rig.mount = rig.aim;
			rig.owner = rig.target;
			rig.offset[1] = front ? 4.f : rig.mount == Parent::Car ? -7.f : -4.f;
			rig.offset[2] = rig.mount == Parent::Car ? 2.5f : 1.8f;
		}
		bindCamera(rig, front ? 2 : m_params[2].i);
		return 0;
	}
	case 0x0679: // ATTACH_CAMERA_TO_VEHICLE
	case 0x067A: // ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_VEHICLE
	case 0x067B: // ATTACH_CAMERA_TO_VEHICLE_LOOK_AT_CHAR
	case 0x067C: // ATTACH_CAMERA_TO_CHAR
	case 0x067D: // ATTACH_CAMERA_TO_CHAR_LOOK_AT_VEHICLE
	case 0x067E: { // ATTACH_CAMERA_TO_CHAR_LOOK_AT_CHAR
		const bool direction = op == 0x0679 || op == 0x067C;
		collectParams(t, direction ? 9 : 7);
		CameraRig rig;
		rig.mount = op <= 0x067B ? Parent::Car : Parent::Char;
		rig.owner = m_params[0].i;
		for (int i = 0; i < 3; ++i) rig.offset[i] = m_params[i+1].f;
		if (direction) {
			ObjectPose local;
			local.rotate(m_params[4].f, m_params[5].f, m_params[6].f);
			for (int i = 0; i < 3; ++i) rig.forward[i] = local.basis[1][i];
		} else {
			rig.aim = op == 0x067A || op == 0x067D ? Parent::Car : Parent::Char;
			rig.target = m_params[4].i;
		}
		rig.tilt = m_params[direction ? 7 : 5].f;
		bindCamera(rig, m_params[direction ? 8 : 6].i);
		return 0;
	}
	case 0x0A25: { // SET_CAMERA_POSITION_UNFIXED
		collectParams(t, 2);
		if (t.faulted || !isfinite(m_params[0].f) || !isfinite(m_params[1].f)) return 0;
		if (m_host && m_host->unfixedCamera(m_params[0].f,m_params[1].f)) {
			m_camera={};
			return 0;
		}
		CameraRig rig = m_camera.rig;
		if (rig.aim == Parent::None) {
			rig.aim = Parent::Char;
			rig.target = 1;
		}
		rig.mount = rig.aim;
		rig.owner = rig.target;
		rig.offset[0] = m_params[0].f;
		rig.offset[1] = m_params[1].f;
		rig.offset[2] = rig.mount == Parent::Car ? 2.5f : 1.8f;
		bindCamera(rig, 2);
		return 0;
	}
	case 0x015F: // SET_FIXED_CAMERA_POSITION
		collectParams(t, 6);
		if (t.faulted) return 2;
		for (int i=0;i<6;++i) if (!isfinite(m_params[i].f)) return 0;
		// Preserve the displayed eye until POINT_CAMERA_AT_POINT starts
		// the next transition, including consecutive fixed shots.
		if (m_camera.pointing && !m_camera.pendingEye) {
			m_camera.mounted = m_camera.fixed;
			if (!m_camera.positioned && m_host) {
				const auto view=m_host->gameCamera();
				for (int i=0;i<3;++i) m_camera.mounted.eye[i]=view.eye[i];
			}
			m_camera.pendingEye = true;
		}
		m_camera.positioned = true;
		for (int i = 0; i < 3; ++i) {
			m_camera.fixed.eye[i] = m_params[i].f;
			m_camera.upOffset[i] = m_params[i+3].f;
		}
		return 0;
	case 0x0160: { // POINT_CAMERA_AT_POINT
		collectParams(t, 4);
		if (t.faulted) return 2;
		const float target[]={m_params[0].f,m_params[1].f,m_params[2].f};
		for (float v : target) if (!isfinite(v)) return 0;
		if (m_params[3].i==1 && m_host) {
			CameraView from=m_host->gameCamera();
			m_camera.apply(from, true);
			m_camera.beginBlend(from);
		} else m_camera.remaining = 0;
		m_camera.point(target);
		return 0;
	}
	case 0x0920: // CAMERA_SET_VECTOR_TRACK
	case 0x0936: { // CAMERA_SET_VECTOR_MOVE
		collectParams(t, 8);
		if (t.faulted) return 2;
		for (int i=0;i<6;++i) if (!isfinite(m_params[i].f)) return 0;
		auto& channel = op == 0x0920 ? m_camera.track : m_camera.move;
		for (int i = 0; i < 3; ++i) {
			channel.from[i] = m_params[i].f;
			channel.to[i] = m_params[i+3].f;
		}
		channel.start(m_params[6].i, m_params[7].i != 0);
		return 0;
	}
	case 0x0922: { // CAMERA_SET_LERP_FOV
		collectParams(t, 4);
		if (t.faulted) return 2;
		if (!isfinite(m_params[0].f) || !isfinite(m_params[1].f)) return 0;
		auto& zoom = m_camera.zoom;
		auto fov = [](float v) { return fminf(170.f, fmaxf(1.f, v)); };
		zoom.from[0] = fov(m_params[0].f);
		zoom.to[0] = fov(m_params[1].f);
		zoom.start(m_params[2].i, m_params[3].i != 0);
		return 0;
	}
	case 0x0925: // CAMERA_RESET_NEW_SCRIPTABLES
		m_camera.resetTracks();
		return 0;
	case 0x092F: // CAMERA_PERSIST_TRACK
	case 0x0930: // CAMERA_PERSIST_POS
	case 0x0931: // CAMERA_PERSIST_FOV
		collectParams(t, 1);
		if (op == 0x092F) m_camera.track.persist = m_params[0].i != 0;
		else if (op == 0x0930) m_camera.move.persist = m_params[0].i != 0;
		else m_camera.zoom.persist = m_params[0].i != 0;
		return 0;
	case 0x0933: // CAMERA_IS_VECTOR_MOVE_RUNNING
	case 0x0934: // CAMERA_IS_VECTOR_TRACK_RUNNING
		updateCompareFlag(t, op == 0x0933 ? m_camera.move.running() : m_camera.track.running());
		return 0;
	case 0x05A0: { // IS_DEBUG_CAMERA_ON
		CameraView view;
		updateCompareFlag(t,m_host && m_host->debugCamera(view));
		return 0;
	}
	case 0x0454: // GET_DEBUG_CAMERA_COORDINATES
	case 0x0463: // GET_DEBUG_CAMERA_POINT_AT
	case 0x068D: // GET_ACTIVE_CAMERA_COORDINATES
	case 0x068E: // GET_ACTIVE_CAMERA_POINT_AT
	case 0x0801: { // GET_CAMERA_FOV
		CameraView view;
		const bool debug = op == 0x0454 || op == 0x0463;
		if (!debug || !m_host || !m_host->debugCamera(view)) {
			refreshCamera();
			view = m_host ? m_host->gameCamera() : CameraView{};
			m_camera.apply(view);
			if (m_host && m_rules.presentation.fixedCollision && !m_camera.rig.active() &&
			    (m_camera.positioned || m_camera.move.enabled || m_host->garageCamera()))
				m_host->clipCamera(view);
		}
		if (op == 0x0801) storeGlobalOrLocalFloat(view.fov);
		else {
			for (int i = 0; i < 3; ++i) m_params[i].f = (op == 0x068D || op == 0x0454) ? view.eye[i] : view.target[i];
			storeParams(t, 3);
		}
		return 0;
	}
	case 0x0460: // SET_INTERPOLATION_PARAMETERS
		collectParams(t,2);
		if (t.faulted) return 2;
		if (isfinite(m_params[0].f) && m_params[1].i>=0) {
			const float stop=m_params[0].f;
			m_camera.nextStop=fmaxf(0,fminf(1,stop>1 ? stop*.01f : stop));
			m_camera.nextMs=m_params[1].i;
		}
		return 0;
	case 0x015A: // RESTORE_CAMERA
		refreshCamera();
		if (m_camera.active()) m_camera.restore(m_host ? m_host->gameCamera() : CameraView{});
		else m_camera = {};
		return 0;
	case 0x02EB: // RESTORE_CAMERA_JUMPCUT
		m_camera = {};
		return 0;
	case 0x0373: // SET_CAMERA_BEHIND_PLAYER
	case 0x03C8: // SET_CAMERA_IN_FRONT_OF_PLAYER
		m_camera = {};
		if (m_host) m_host->faceCamera(op == 0x03C8);
		return 0;
	case 0x02A3: // SWITCH_WIDESCREEN on
		collectParams(t, 1);
		if (t.faulted) return 2;
		m_rules.scriptWidescreen = m_params[0].i != 0;
		if (m_host) m_host->switchWidescreen(m_rules.scriptWidescreen);
		return 0;
	case 0x070C: // EXPLODE_CAR_IN_CUTSCENE
	case 0x08CB: { // EXPLODE_CAR_IN_CUTSCENE_SHAKE_AND_BITS
		const bool defaults = op == 0x070C;
		collectParams(t, defaults ? 1 : 4);
		if (m_host && m_host->explodeSceneCar(m_params[0].i, defaults || m_params[2].i,
		                                     defaults || m_params[3].i) && (defaults || m_params[1].i)) {
			auto& fx = m_rules.presentation;
			fx.pattern = 1;
			fx.duration = fx.shakeMs = 350;
			fx.amplitude = 1.5f;
		}
		return 0;
	}
	case 0x08D1: { // GET_CUTSCENE_OFFSET
		float offset[3]{};
		if (m_host) m_host->sceneOffset(offset);
		for (float v : offset) storeGlobalOrLocalFloat(v);
		return 0;
	}
	case 0x08F0: { // APPEND_TO_NEXT_CUTSCENE
		char model[24], anim[24];
		readTextLabel(t, model, sizeof model);
		readTextLabel(t, anim, sizeof anim);
		if (m_host && !t.faulted) m_host->appendSceneModel(model, anim);
		return 0;
	}
	case 0x07B1: { // GET_BEAT_PROXIMITY
		collectParams(t, 1);
		int time = 0, type = 0, index = -1;
		if (m_host) m_host->beatProximity(m_params[0].i, time, type, index);
		storeGlobalOrLocalInt(time);
		storeGlobalOrLocalInt(type);
		storeGlobalOrLocalInt(index);
		return 0;
	}
	case 0x0822: // SET_FIRST_PERSON_IN_CAR_CAMERA_MODE
		collectParams(t, 1);
		m_camera.bumper = m_params[0].i != 0;
		return 0;
	case 0x093D: // SET_CINEMA_CAMERA
		collectParams(t, 1);
		m_camera.cinema = m_params[0].i != 0;
		return 0;
	case 0x0952: // PRELOAD_BEAT_TRACK
		collectParams(t, 1);
		if (m_host) m_host->preloadBeat(m_params[0].i);
		return 0;
	case 0x0953: // GET_BEAT_TRACK_STATUS
		storeGlobalOrLocalInt(m_host ? m_host->beatStatus() : 0);
		return 0;
	case 0x0954: // PLAY_BEAT_TRACK
		if (m_host) m_host->playBeat();
		return 0;
	case 0x0955: // STOP_BEAT_TRACK
		if (m_host) m_host->stopBeat();
		return 0;
	case 0x0991: // PAUSE_CURRENT_BEAT_TRACK
		collectParams(t, 1);
		if (m_host) m_host->pauseBeat(m_params[0].i != 0);
		return 0;
	case 0x02E4: { // LOAD_CUTSCENE "name"
		char nm[16];
		readTextLabel(t, nm, sizeof nm);
		if (m_host) m_host->loadCutscene(nm);
		return 0;
	}
	case 0x06B9: // HAS_CUTSCENE_LOADED
		updateCompareFlag(t, !m_host || m_host->hasCutsceneLoaded());
		return 0;
	case 0x02E7: // START_CUTSCENE
		if (m_host) m_host->startCutscene();
		return 0;
	case 0x02E8: // GET_CUTSCENE_TIME -> ms
		storeGlobalOrLocalInt((int32_t)(m_host ? m_host->getCutsceneTimeMs() : 0));
		return 0;
	case 0x02E9: // HAS_CUTSCENE_FINISHED
		updateCompareFlag(t, !m_host || m_host->hasCutsceneFinished());
		return 0;
	case 0x02EA: // CLEAR_CUTSCENE
		if (m_host) m_host->clearCutscene();
		return 0;
	case 0x0244: // SET_CUTSCENE_OFFSET x y z
		collectParams(t, 3);
		return 0;
	case 0x054C: { // LOAD_MISSION_TEXT "table"
		char tbl[16];
		readTextLabel(t, tbl, sizeof tbl);
		if (m_host) m_host->loadMissionText(tbl);
		return 0;
	}
	case 0x0394: // PLAY_MISSION_PASSED_TUNE id
		collectParams(t, 1);
		if (m_host) m_host->playMissionPassedTune(m_params[0].i);
		return 0;
	case 0x030C: // PLAYER_MADE_PROGRESS
	case 0x030D: // SET_PROGRESS_TOTAL
	case 0x058C: { // GET_PROGRESS_PERCENTAGE
		// CStats::GetPercentageProgress. Respect a script-provided maximum.
		constexpr int made=0,total=1;
		if (op!=0x058C) collectParams(t,1);
		if (t.faulted) return 2;
		const float progress=m_host ? m_host->getFloatStat(made) : 0.f;
		if (op==0x058C) {
			const float maximum=m_host ? m_host->getFloatStat(total) : 0.f;
			storeGlobalOrLocalFloat(fminf(100.f,fmaxf(0.f,progress)*100.f/(maximum>0 ? maximum : 187.f)));
		} else if (m_host && op==0x030D) m_host->setFloatStat(total,fmaxf(0.f,(float)m_params[0].i));
		else if (m_host) m_host->setFloatStat(made,fmaxf(0.f,progress+m_params[0].i));
		return 0;
	}
	case 0x0318: { // REGISTER_MISSION_PASSED "name"
		// CStats::LastMissionPassedName is an eight-byte GXT key.
		char nm[sizeof m_lastMission];
		readTextLabel(t, nm, sizeof nm);
		if (t.faulted) return 2;
		memcpy(m_lastMission,nm,sizeof nm);
		if (m_host) m_host->setIntStat(147,(int32_t)((uint32_t)missionsPassed()+1u));
		return 0;
	}
	case 0x0904: { // GET_HUD_COLOUR
		collectParams(t, 1);
		if (t.faulted) return 2;
		const auto c = hudColour(m_params[0].i);
		m_params[0].i = c.r; m_params[1].i = c.g; m_params[2].i = c.b; m_params[3].i = c.a;
		storeParams(t, 4);
		return 0;
	}
	case 0x075B: // SET_RADAR_ZOOM
	case 0x09AC: // HIDE_ALL_FRONTEND_BLIPS
	case 0x09A6: { // SHOW_BLIPS_ON_ALL_LEVELS
		collectParams(t, 1);
		if (t.faulted) return 2;
		auto* radar = m_host ? m_host->scriptRadar() : nullptr;
		if (!radar) return 0;
		const int value = m_params[0].i;
		if (op == 0x075B) radar->zoom = value > 0 ? value : 0;
		else if (op == 0x09AC) radar->hideFrontend = value != 0;
		else if (radar->allLevels != (value != 0)) {
			radar->allLevels = value != 0;
			++radar->version;
		}
		return 0;
	}
	case 0x03DC: // ADD_BLIP_FOR_PICKUP
		collectParams(t, 1);
		if (t.faulted) return 2;
		storeGlobalOrLocalInt(m_host ? m_host->addBlipForPickup(m_params[0].i) : 0);
		return 0;
	case 0x0161: // ADD_BLIP_FOR_CAR_OLD
	case 0x0167: { // ADD_BLIP_FOR_COORD_OLD
		const int n = op == 0x0161 ? 1 : 3;
		collectParams(t, n + 2);
		if (t.faulted) return 2;
		int h = 0;
		if (m_host) {
			h = n == 1 ? m_host->addBlipForCar(m_params[0].i)
			           : m_host->addBlipForCoord(m_params[0].f, m_params[1].f, m_params[2].f, 0);
			if (h > 0) {
				m_host->changeBlipColour(h, m_params[n].i);
				if (auto* radar = m_host->scriptRadar()) radar->display(h, m_params[n+1].i);
			}
		}
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x018A: { // ADD_BLIP_FOR_COORD x y z -> handle
		collectParams(t, 3);
		const int b = m_host ? m_host->addBlipForCoord(m_params[0].f, m_params[1].f, m_params[2].f, 0) : 0;
		storeGlobalOrLocalInt(b);
		return 0;
	}
	case 0x0570: // ADD_SHORT_RANGE_SPRITE_BLIP_FOR_CONTACT_POINT
	case 0x02A7: { // ADD_SPRITE_BLIP_FOR_CONTACT_POINT
		collectParams(t,4);
		if (t.faulted) return 2;
		auto* r = m_host ? m_host->scriptRadar() : nullptr;
		const int h = r ? r->add(ScriptRadar::Contact,m_params[3].i,m_params[0].f,
		                         m_params[1].f,m_params[2].f,m_host->objectArea()) : 0;
		if (h) { r->get(h)->display=3; r->get(h)->shortRange=op==0x0570; }
		storeGlobalOrLocalInt(h);
		return 0;
	}
	case 0x04CE: // ADD_SHORT_RANGE_SPRITE_BLIP_FOR_COORD
	case 0x02A8: { // ADD_SPRITE_BLIP_FOR_COORD x y z sprite -> handle
		collectParams(t, 4);
		if (t.faulted) return 2;
		const int b = m_host ? m_host->addBlipForCoord(m_params[0].f, m_params[1].f, m_params[2].f, m_params[3].i) : 0;
		if (b && op==0x04CE) if (auto* r=m_host->scriptRadar())
			if (auto* m=r->get(b)) m->shortRange=true;
		storeGlobalOrLocalInt(b);
		return 0;
	}
	case 0x0186: { // ADD_BLIP_FOR_CAR car -> handle
		collectParams(t, 1);
		const int b = m_host ? m_host->addBlipForCar(m_params[0].i) : 0;
		storeGlobalOrLocalInt(b);
		return 0;
	}
	case 0x0164: // REMOVE_BLIP handle
		collectParams(t, 1);
		if (m_host) m_host->removeBlip(m_params[0].i);
		return 0;
	case 0x0165: // CHANGE_BLIP_COLOUR handle colour
		collectParams(t, 2);
		if (m_host) m_host->changeBlipColour(m_params[0].i, m_params[1].i);
		return 0;
	case 0x07BF: // SET_BLIP_ALWAYS_DISPLAY_ON_ZOOMED_RADAR
	case 0x08DC: { // SET_BLIP_ENTRY_EXIT
		collectParams(t,op==0x07BF ? 2 : 4);
		if (t.faulted) return 2;
		auto* radar=m_host ? m_host->scriptRadar() : nullptr;
		auto* marker=radar ? radar->get(m_params[0].i) : nullptr;
		if (!marker) return 0;
		if (op==0x07BF) {
			if (marker->always==(m_params[1].i!=0)) return 0;
			marker->always=m_params[1].i!=0;
		} else {
			const int index=m_host->nearestEntry(m_params[1].f,m_params[2].f,m_params[3].f);
			// A failed rebind clears the previous door, keeping the target intact.
			if (index < -1 || index > 32767 || index == marker->entry) return 0;
			marker->entry=index;
		}
		++radar->version;
		return 0;
	}
	case 0x0168: // CHANGE_BLIP_SCALE
	case 0x08FB: // SET_COORD_BLIP_APPEARANCE
	case 0x018B: { // CHANGE_BLIP_DISPLAY
		collectParams(t, 2);
		if (t.faulted) return 2;
		auto* radar = m_host ? m_host->scriptRadar() : nullptr;
		if (!radar) return 0;
		const int h = m_params[0].i, value = m_params[1].i;
		if (op == 0x0168) radar->scale(h, value);
		else if (op == 0x08FB) radar->appearance(h, value);
		else radar->display(h, value);
		return 0;
	}

#ifndef ARM9
	case 0x0B61: // SAMP_IS_MY_PLAYER_SPAWNED
		updateCompareFlag(t,m_host && m_host->networkUI(op,0)>0);
		return 0;
	case 0x0BD0: // SAMP_SEND_REQUEST_SPAWN
		if (m_host) m_host->networkUI(op,0);
		return 0;
	case 0x0B47: // SAMP_CLOSE_ACTIVE_DIALOG_WITH_BUTTON
	case 0x0B49: // SAMP_SELECT_ACTIVE_DIALOG_LIST_ITEM
	case 0x0B4C: // SAMP_IS_DIALOG_ACTIVE
		collectParams(t,1);
		if (t.faulted) return 2;
		updateCompareFlag(t,m_host && m_host->networkUI(op,m_params[0].i)>=0);
		return 0;
	case 0x0B48: // SAMP_GET_ACTIVE_DIALOG_SELECTED_LIST_ITEM
	case 0x0B4D: // SAMP_GET_DIALOG_STYLE
	case 0x0B4E: // SAMP_GET_DIALOG_ID
	case 0x0B54: { // SAMP_GET_DIALOG_LIST_ITEMS_COUNT
		const int result=m_host ? m_host->networkUI(op,0) : -1;
		storeGlobalOrLocalInt(result);
		updateCompareFlag(t,result>=0);
		return 0;
	}
#endif

	default: {
		// Complete GTA SA stock opcode parameter-metadata table (0x0000..0x0A4E):
		// safely consumes exact typed arguments + outputs + varargs without IP desync.
		if (op < k_opcodeMetaCount) {
			const uint16_t meta = k_opcodeMeta[op];
			const int totalFixed = meta & 31;
			if (totalFixed < 31) {
				const int numOut = (meta >> 5) & 15;
				const int numIn = totalFixed > numOut ? totalFixed - numOut : 0;
				const bool isCond = (meta & (1u << 9)) != 0;
				const bool defTrue = (meta & (1u << 10)) != 0;
				const bool isVar = (meta & (1u << 11)) != 0;
				bool ok = true;
				for (int i = 0; i < numIn && ok; i++) ok = skipOneParam(t, false);
				for (int i = 0; i < numOut && ok; i++) ok = skipOneParam(t, true);
				if (isVar && ok) {
					for (;;) {
						uint8_t peek = 0;
						if (!readBytes(t.ip, &peek, 1, t.codeSlot())) { ok = false; break; }
						if (peek == PARAM_END) { t.ip++; break; }
						ok = skipOneParam(t, false);
						if (!ok) break;
					}
				}
				if (ok && !t.faulted) {
					if (isCond) updateCompareFlag(t, defTrue);
					m_stats.stubbedOpcodes++;
					if (m_host) m_host->onStubbedOpcode(op);
					return 0;
				}
			}
		}
		// Genuine invalid/unknown opcode: record diagnostics and halt only this thread.
		m_stats.unknownOpcodes++;
		m_stats.lastUnknownOp = op;
		m_stats.lastUnknownIp = opIp;
		memcpy(m_stats.lastUnknownThread, t.name, sizeof m_stats.lastUnknownThread);
		t.faulted = true;
		if (m_host) m_host->onUnknownOpcode(op, opIp, t.name);
		return 2;
	}
	}
}

Param* Vm::gymGlobal(Thread& t, uint16_t off) {
	if (off==12) return &t.locals[0]; // PLAYER_ACTOR
	if (off==0x8900) return &t.locals[20]; // dumbbell load
	if (off==0x065c) return &t.locals[21]; // current fat
	t.faulted=true;
	return nullptr;
}

// Run only the stock reward instructions. The PC minigames expect MAIN's
// scratch globals, menus and pad timing. Validate every instruction before
// dispatch, and never run the intervening jumps or evict another stream.
bool Vm::gymReward(GymSet set, int branch) {
	if (!shopAvailable() || branch<1 || branch>3 || set>GymSet::Lesson) return false;
	int slot=0;
	while (slot<MAX_STREAM_SLOTS && m_streamSlots[slot].data) ++slot;
	if (slot==MAX_STREAM_SLOTS) return false;

	uint8_t code[33];
	unsigned size=0, steps=0;
	if (set==GymSet::Lesson) {
		static constexpr uint32_t offsets[]={2756306,2762053,2767594};
		const uint8_t give[]={0xfe,7,2,12,0,4,uint8_t(4+branch),4,6};
		size=sizeof give;
		if (!readBytes(offsets[branch-1],code,size) || memcmp(code,give,size)) return false;
		steps=1;
	} else {
		struct Workout { const char* file; unsigned start; };
		static constexpr Workout sets[]={
			{"gymdumb.scm",5688}, {"gymtread.scm",5129},
			{"gymbench.scm",5567}, {"gymbike.scm",6032}
		};
		const auto& w=sets[unsigned(set)];
		const bool strength=set==GymSet::Bench || set==GymSet::Weights;
		const bool bench=set==GymSet::Bench;
		int index=0;
		while (index<m_imgCount && !eqNoCase(m_imgDir[index].name,w.file)) ++index;
		if (!m_imgFile || index==m_imgCount) return false;
		const auto& entry=m_imgDir[index];
		const unsigned length=strength ? 413 : 71;
		uint8_t window[413];
		if (entry.size<w.start+length || fseek(m_imgFile,entry.offset+w.start,SEEK_SET) ||
		    fread(window,1,length,m_imgFile)!=length) return false;
		auto append=[&](unsigned at,const uint8_t* expected,unsigned len) {
			if (at+len>length || size+len>sizeof code || memcmp(window+at,expected,len)) return false;
			memcpy(code+size,window+at,len);
			size+=len;
			++steps;
			return true;
		};
		// Level one sets the load to 5.0 in local 20 or private global 0x8900.
		if (strength) {
			const uint8_t load[]={uint8_t(bench?7:5),0,uint8_t(bench?3:2),uint8_t(bench?20:0),
			                      uint8_t(bench?0:0x89),6,0,0,0xa0,0x40};
			const uint8_t gain[]={0x24,6,4,23,load[2],load[3],load[4]};
			if (!append(0,load,sizeof load) || !append(287,gain,sizeof gain)) return false;
		} else {
			const uint8_t gain[]={0x24,6,4,22,6,0,0,0x80,0x40};
			if (!append(62,gain,sizeof gain)) return false;
		}
		const unsigned at=strength ? 376 : 0;
		const uint8_t fat[]={0x53,6,4,21,2,0x5c,6};
		const uint8_t loss[]={0x26,6,4,21,6,0,0,uint8_t(strength?0x80:0),uint8_t(strength?0x3f:0x41)};
		if (!append(at,fat,sizeof fat) || !append(at+28,loss,sizeof loss)) return false;
	}

	Thread t{};
	t.mapScript=Thread::Gym;
	t.locals=t.inlineLocals;
	t.localCount=MAX_LOCAL_VARS+MAX_TIMERS;
	t.locals[0].i=1;
	t.active=true;
	t.streamSlot=slot;
	m_streamSlots[slot]={-1,false,size,code,false};
	bool traced=false;
	for (unsigned i=0;i<steps;++i) {
		if (i+1==steps && set!=GymSet::Lesson && t.locals[21].f<1.f) break;
		if (stepThread(t,traced)!=0 || t.faulted) break;
	}
	m_streamSlots[slot]={-1,false,0,nullptr,false};
	return !t.faulted && (t.ip==size || (set!=GymSet::Lesson && t.locals[21].f<1.f && t.ip+9==size));
}

// PSHOP (FOODBRAINS). Run only the branch's five SET_LVAR_FLOATs and
// SET_LVAR_INT_TO_CONSTANT. The native visit owns the vendor and the menu.
void Vm::visitRestaurant(Restaurant branch) {
	if (branch==m_restaurant.branch) return;
	leaveRestaurant();
	if (branch<Pizza || branch>Burger || !shopAvailable()) return;
	auto& r=m_restaurant;
	r.branch=branch;
	constexpr int script=29;
	const bool borrowed=!isStreamedScriptLoaded(script);
	if (!loadStreamedScript(script)) return;
	const int slot=findStreamSlot(script);
	const auto& code=m_streamSlots[slot];
	uint32_t hash=2166136261u;
	if (code.size>=597)
		for (unsigned i=0;i<597;++i) hash=(hash^code.data[i])*16777619u;
	if (hash==0x4036b4d6u) {
		Thread t{};
		t.streamSlot=slot;
		t.ip=81+157*(branch-1);
		t.locals=t.inlineLocals;
		t.localCount=MAX_LOCAL_VARS+MAX_TIMERS;
		t.active=true;
		bool traced=false;
		for (int i=0;i<6;++i) if (stepThread(t,traced)!=0 || t.faulted) break;
		if (!t.faulted && t.locals[11].i>0) {
			// Run FOODBRAINS' ADD_ATTRACTOR with the native counter handling its sequence.
			t.ip=574;
			t.locals[8].i=0;
			if (!stepThread(t,traced) && !t.faulted) r.attractor=t.locals[9].i;
			r.model=t.locals[11].i;
			for (int i=0;i<3;++i) r.counter[i]=t.locals[3+i].f;
			r.counter[1]-=2.f; // customer side of the south-facing till
		}
	}
	if (borrowed) unloadStreamedScript(script);
}

void Vm::closeCounter(Counter& r) {
	if (r.panel) {
		deletePanel(findPanel(r.panel));
		r.panel=0;
		m_menuKeys=0;
	}
}

void Vm::leaveRestaurant() {
	if (!m_restaurant.branch) return;
	closeCounter(m_restaurant);
	if (auto* a=spot(m_restaurant.attractor)) clearSpot(*a);
	const auto previous=m_restaurant;
	m_restaurant={};
	if (!m_host) return;
	if (previous.marker) m_host->removeSphere(previous.marker);
	if (previous.actor) m_host->deleteChar(previous.actor);
	if (previous.requested) m_host->removeAnimation("food");
}

const ShopItem* Vm::meal(Restaurant branch,int row) const {
	static constexpr const char* names[]={"fdpiza","fdchick","fdburg"};
	if (branch<Pizza || branch>Burger || unsigned(row)>=4) return nullptr;
	for (const auto& shop:shops) {
		if (!eqNoCase(shop.name,names[branch-1]) || row>=shop.count) continue;
		const auto& item=shopItems[shopStock[shop.start+row]];
		if (item.kind==ShopItem::Meal || item.kind==ShopItem::Calories) return &item;
	}
	return nullptr;
}

int Vm::mealPrice(Restaurant branch,int row) const {
	const auto* item=meal(branch,row);
	return item ? priceOf(*item) : -1;
}

bool Vm::ryderMeal() {
	const auto* item=meal(Pizza,3);
	if (!item || !m_host) return false;
	return buyItem(*item,m_host->getMoney()<priceOf(*item));
}

// AMUNAT (AMMU, stream 60) writes into MAIN's shared globals. Read just the
// verified setup window and apply its branch offsets privately, as in gymReward.
void Vm::visitAmmu(int branch) {
	if (branch==m_ammu.branch) return;
	leaveAmmu();
	if (branch<1 || branch>5 || !shopAvailable() || !m_imgFile) return;
	auto& r=m_ammu;
	r.branch=branch;
	int i=0;
	while (i<m_imgCount && !eqNoCase(m_imgDir[i].name,"ammu.scm")) ++i;
	if (i==m_imgCount) return;
	const auto& e=m_imgDir[i];
	constexpr unsigned start=0x20d, end=0x58c;
	uint8_t setup[end-start];
	if (e.size<end || fseek(m_imgFile,e.offset+start,SEEK_SET) ||
	    fread(setup,1,sizeof setup,m_imgFile)!=sizeof setup) return;
	uint32_t hash=2166136261u;
	for (auto byte:setup) hash=(hash^byte)*16777619u;
	if (hash!=0x2ed3ca94u) return;
	char name[]="ammun1";
	name[5]+=branch-1;
	for (const auto& shop:shops)
		if (eqNoCase(shop.name,name) && shop.count==16) r.stock=&shop;
	if (!r.stock) return;
	// SET_VAR_FLOAT encodes its constant six bytes after the opcode.
	auto value=[&](unsigned ip) {
		float v;
		memcpy(&v,setup+ip-start+6,sizeof v);
		return v;
	};
	static constexpr unsigned offsets[]={0x325,0x38d,0x3f5,0x45d,0x4be};
	for (int axis=0;axis<3;++axis) {
		const float delta=value(offsets[branch-1]+10*axis);
		r.counter[axis]=value(0x520+18*axis)+delta;
		r.clerk[axis]=value(0x556+18*axis)+delta;
	}
	r.model=setup[6] | (setup[7]<<8);
}

void Vm::leaveAmmu() {
	if (!m_ammu.branch) return;
	closeCounter(m_ammu);
	const int actor=m_ammu.actor, marker=m_ammu.marker;
	m_ammu={};
	if (m_host && marker) m_host->removeSphere(marker);
	if (m_host && actor) m_host->deleteChar(actor);
}

const ShopItem* Vm::ammuItem(int row) const {
	const auto& r=m_ammu;
	if (!r.stock || unsigned(row)>=8) return nullptr;
	const auto& item=shopItems[shopStock[r.stock->start+8*r.page+row]];
	return item.kind==ShopItem::Inventory || item.kind==ShopItem::Armour ? &item : nullptr;
}

int Vm::ammuPrice(int row) const {
	const auto* item=ammuItem(row);
	return item ? priceOf(*item) : -1;
}

void Vm::ammuPage(ScriptMenu& panel,int page) {
	m_ammu.page=page;
	m_ammu.feedback=AmmuShop::Browse;
	for (int row=0;row<8;++row) {
		auto& cell=panel.columns[0].cells[row];
		cell={};
		if (const auto* item=ammuItem(row)) memcpy(cell.key,item->label,8);
	}
	panel.selected=panel.accepted=-1;
	panel.refresh();
}

void Vm::browseAmmu(bool near,bool interact) {
	auto& r=m_ammu;
	if (!r.branch || !r.model) return;
	if (!shopAvailable()) { leaveAmmu(); return; }
	if (!atCounter(r,near,r.clerk)) return;
	if (!r.panel) {
		if (!interact || activePanel()) return;
		auto* panel=createPanel();
		if (!panel) return;
		m_host->setPlayerHeading(180.f);
		r.panel=panel->handle;
		panel->interactive=panel->background=true;
		panel->count=1;
		ammuPage(*panel,0);
		say(r.actor,333,0x0947);
		m_menuKeys=16;
		return;
	}
	auto* p=findPanel(r.panel);
	if (!p || p!=activePanel() || m_host->isButtonPressed(0,17)) { closeCounter(r); return; }
	const auto* item=ammuItem(p->accepted);
	p->accepted=-1;
	if (!item) return;
	const bool armour=item->kind==ShopItem::Armour;
	const int held=armour ? m_host->charArmour(1) : m_host->getCharWeaponAmmo(1,item->inventory);
	if (armour ? held>=m_host->playerMaxArmour() : Inventory::amount(held,item->extra)==held)
		r.feedback=AmmuShop::Full;
	else if (m_host->getMoney()<priceOf(*item)) r.feedback=AmmuShop::Poor;
	else r.feedback=buyItem(*item) ? AmmuShop::Bought : AmmuShop::Unavailable;
	if (r.feedback==AmmuShop::Bought || r.feedback==AmmuShop::Poor)
		say(r.actor,r.feedback==AmmuShop::Bought ? 323 : 324,0x0947);
}

bool Vm::atCounter(Counter& r,bool near,const float* clerk) {
	if (!r.actor) {
		closeCounter(r);
		if (r.retry && int32_t(m_timeMs-r.retry)<0) return false;
		r.retry=m_timeMs+250;
		if (!m_host->prepareVendor(r.model)) return false;
		r.actor=m_host->createVendor(4,r.model,clerk[0],clerk[1],clerk[2]);
		if (!r.actor) return false;
		m_host->setCharHeading(r.actor,clerk[1]>r.counter[1] ? 180.f : 0.f);
		if (&r==&m_restaurant) {
			if (auto* a=spot(m_restaurant.attractor)) useAttractor(r.actor,*a,true);
		}
		if (&r==&m_restaurant && !m_host->animationLoaded("food")) {
			m_host->requestAnimation("food");
			m_restaurant.requested=true;
		}
	}
	const bool closed=m_host->isCharDead(r.actor);
	if ((near || closed) && r.marker) {
		m_host->removeSphere(r.marker);
		r.marker=0;
	}
	if (!near || closed) {
		closeCounter(r);
		if (!closed && !r.marker) r.marker=m_host->addSphere(r.counter[0],r.counter[1],r.counter[2],1.5f);
		return false;
	}
	return true;
}

void Vm::orderFood(bool near, bool interact) {
	auto& r=m_restaurant;
	if (!r.branch || !m_host || !r.model || r.full) return;
	if (!shopAvailable()) { leaveRestaurant(); return; }
	const float clerk[]={r.counter[0],r.counter[1]+2.f,r.counter[2]};
	if (!atCounter(r,near,clerk)) return;
	if (!r.panel) {
		if (!interact || activePanel()) return;
		auto* p=createPanel();
		if (!p) return;
		m_host->setPlayerHeading(0.f);
		say(r.actor,333,0x0947);
		r.panel=p->handle;
		p->interactive=p->background=true;
		p->count=1;
		for (int i=0;i<4;++i)
			if (const auto* item=meal(r.branch,i)) memcpy(p->columns[0].cells[i].key,item->label,8);
		p->refresh();
		m_menuKeys=16; // require a fresh A press after opening
		r.broke=false;
		return;
	}
	auto* p=findPanel(r.panel);
	if (!p || p!=activePanel() || m_host->isButtonPressed(0,17)) { closeCounter(r); return; }
	const int row=p->accepted;
	p->accepted=-1;
	if (r.broke && m_host->getMoney()>=mealPrice(r.branch,p->selected)) r.broke=false;
	if (row<0 || (r.nextOrder && int32_t(m_timeMs-r.nextOrder)<0)) return;
	const auto* item=meal(r.branch,row);
	if (!item) return;
	r.broke=m_host->getMoney()<priceOf(*item);
	if (r.broke) { say(r.actor,324,0x0947); return; }
	if (!r.meals) {
		r.initialHealth=m_host->getPlayerHealth();
		r.initialFat=m_host->getFloatStat(21);
	}
	buyItem(*item);
	r.nextOrder=m_timeMs+1100;
	// JFUD: the eleventh purchase restores pre-meal fat and costs health.
	if (++r.meals==11) {
		r.full=true;
		m_host->setFloatStat(21,r.initialFat);
		m_host->setCharHealth(1,r.initialHealth>20 ? r.initialHealth-10 : 10);
		closeCounter(r);
	}
	say(r.actor,r.full ? 325 : 323,0x0947);
	if (m_host->animationLoaded("food")) {
		static constexpr const char* clips[]={"EAT_Pizza","EAT_Chicken","EAT_Burger"};
		Animation a{};
		strcpy(a.name,r.full ? "EAT_Vomit_P" : clips[r.branch-1]);
		strcpy(a.block,"food");
		a.task=0x0605;
		a.ms=r.full ? 3000 : 1100;
		a.blend=8;
		a.lockX=a.lockY=true;
		m_host->playAnimation(1,a);
	}
}

int Vm::customPlate(Thread& t,bool design) {
#ifdef ARM9
	(void)design;
	return skipOneParam(t,false) && skipOneParam(t,false) ? 0 : 2;
#else
	collectParams(t,design ? 2 : 1);
	if (t.faulted) return 2;
	int id=m_params[0].i;
	char text[9]{};
	if (!design) readTextLabel(t,text,sizeof text);
	if (t.faulted) return 2;
	if (auto* plate=m_rules.plates.reserve(id)) {
		if (design) plate->design=unsigned(m_params[1].i)<3 ? m_params[1].i : -1;
		else memcpy(plate->text,text,sizeof text);
	}
	return 0;
#endif
}

void Vm::selectShop(const char* name) {
	m_shop=shopByName(name);
	memset(m_shopName,0,sizeof m_shopName);
	if (m_shop) memcpy(m_shopName,name,strlen(m_shop->name));
}

} // namespace scm
