#include "game/animstore.h"

#include <string.h>

#include "engine/hash.h"
#include "mem/mem.h"
#include "platform/anim_source.h"

namespace animstore {

using DirRef = anim_source::Entry;

struct Block {
	anim_source::Reader* reader;
	uint32_t count;
	uint32_t blockHash;  // fnv1a(animation block name)
	DirRef* dir;         // sorted by hash
};

struct Clip {
	uint32_t hash;
	uint32_t size;
	uint32_t lastUse;
	uint16_t refs;
	uint8_t block;
	uint8_t pinned;
	uint8_t used;
	void* data;
};

// Native block IDs are stable. Script-only slots can be recycled independently.
static constexpr int SCRIPT_BASE = mem::budget::MAX_ANIM_BLOCKS;
static constexpr int SCRIPT_COUNT = 8 + 3; // room for the three optional gym styles
static Block s_blocks[SCRIPT_BASE + SCRIPT_COUNT];
struct Request { char file[32]; uint32_t hash; };
static Request s_requests[SCRIPT_COUNT];
static Request* s_greeting;
static void dropRequest(int i);
static int s_numBlocks;
static Clip* s_clips;
static int s_numClips;
static uint32_t s_bytes, s_clock;

void init() {
	if (!s_clips)
		s_clips = (Clip*)mem::zalloc(mem::budget::MAX_ANIM_CLIPS * sizeof(Clip), mem::TAG_ANIM);
}

static bool readAt(const Block& b, uint32_t off, void* dst, uint32_t size) {
	return anim_source::read(b.reader, off, dst, size);
}

static void install(int slot, anim_source::Reader* reader, const anim_source::Directory& dir) {
	Block b{ reader, dir.count, dir.hash, dir.entries };
	// insertion sort: directories are a few hundred entries, once per load
	for (uint32_t i = 1; i < b.count; i++) {
		const DirRef v = b.dir[i];
		uint32_t j = i;
		for (; j > 0 && b.dir[j - 1].hash > v.hash; j--) b.dir[j] = b.dir[j - 1];
		b.dir[j] = v;
	}
	s_blocks[slot] = b;
}

static int addBlock(anim_source::Reader* reader, const anim_source::Directory& dir) {
	install(s_numBlocks, reader, dir);
	return s_numBlocks++;
}

int openFile(const char* path) {
	init();
	if (!s_clips || s_numBlocks >= mem::budget::MAX_ANIM_BLOCKS) return NO_BLOCK;
	anim_source::Directory dir{};
	anim_source::Reader* reader = anim_source::openFile(path, dir);
	return reader ? addBlock(reader, dir) : NO_BLOCK;
}

int openArchive(const char* entry) {
	init();
	if (!s_clips || s_numBlocks >= mem::budget::MAX_ANIM_BLOCKS) return NO_BLOCK;
	anim_source::Directory dir{};
	anim_source::Reader* reader = anim_source::openArchive(entry, dir);
	return reader ? addBlock(reader, dir) : NO_BLOCK;
}

int findBlock(const char* name) {
	const uint32_t h = sa_hash::fnv1a(name);
	for (int i = 0; i < s_numBlocks; i++)
		if (s_blocks[i].blockHash == h) return i;
	return NO_BLOCK;
}

static bool validBlock(int block) {
	return (unsigned)block < SCRIPT_BASE + SCRIPT_COUNT && s_blocks[block].reader;
}

static const DirRef* lookup(int block, uint32_t h) {
	if (!validBlock(block)) return nullptr;
	const Block& b = s_blocks[block];
	uint32_t lo = 0, hi = b.count;
	while (lo < hi) {
		const uint32_t mid = (lo + hi) / 2;
		if (b.dir[mid].hash < h) lo = mid + 1;
		else hi = mid;
	}
	return lo < b.count && b.dir[lo].hash == h ? &b.dir[lo] : nullptr;
}

bool hasClip(int block, const char* name) { return name && lookup(block, sa_hash::fnv1a(name)); }

anim::Clip readSceneClip(int block, const char* name, void* (*allocate)(uint32_t)) {
	const DirRef* d = lookup(block, sa_hash::fnv1a(name));
	void* data = d ? allocate(d->size) : nullptr;
	return { data && readAt(s_blocks[block], d->offset, data, d->size) ? data : nullptr };
}

static void evict(Clip& c) {
	s_bytes -= c.size;
	mem::free(c.data);
	c = {};
	s_numClips--;
}

int scriptBlock(const char* name) {
	if (!name || !*name) return NO_BLOCK;
	const int existing = findBlock(name);
	if (existing != NO_BLOCK) return existing;
	const uint32_t h = sa_hash::fnv1a(name);
	for (int i = 0; i < SCRIPT_COUNT; ++i)
		if (s_requests[i].file[0] && s_requests[i].hash == h && validBlock(SCRIPT_BASE + i))
			return SCRIPT_BASE + i;
	return NO_BLOCK;
}

bool scriptBlockPending(const char* name) {
	if (!name || !*name) return false;
	const uint32_t h=sa_hash::fnv1a(name);
	for (int i=0;i<SCRIPT_COUNT;++i)
		if (s_requests[i].file[0] && s_requests[i].hash==h) return !validBlock(SCRIPT_BASE+i);
	return false;
}

void requestScriptBlock(const char* name) {
	if (!name || !*name || findBlock(name) != NO_BLOCK) return;
	const size_t len = strlen(name);
	if (len > sizeof s_requests[0].file - 5) return;
	const uint32_t h = sa_hash::fnv1a(name);
	Request* freeSlot = nullptr;
	for (auto& r : s_requests) {
		if (r.file[0] && r.hash == h) {
			if (&r==s_greeting) s_greeting=nullptr; // now owned by a mission
			return;
		}
		if (!r.file[0] && !freeSlot) freeSlot = &r;
	}
	if (!freeSlot && s_greeting) {
		freeSlot=s_greeting;
		dropRequest(int(freeSlot-s_requests));
	}
	if (!freeSlot) return;
	freeSlot->hash = h;
	memcpy(freeSlot->file, name, len);
	memcpy(freeSlot->file + len, ".ifp", 5);
}

// Queue in the last spare slot. Script requests can reclaim it even while
// the two reference-counted handshake clips are playing.
void requestGreeting() {
	if (s_greeting || scriptBlock("gangs")!=NO_BLOCK || scriptBlockPending("gangs")) return;
	for (int i=SCRIPT_COUNT-1;i>=0;--i) if (!s_requests[i].file[0]) {
		s_greeting=&s_requests[i];
		s_greeting->hash=sa_hash::fnv1a("gangs");
		strcpy(s_greeting->file,"gangs.ifp");
		break;
	}
}

static constexpr const char* gyms[] = {"fight_b", "fight_c", "fight_d"};

int readyFightStyle(int style) {
	if (style < 5 || style > 7) return 0;
	const char* name = gyms[style - 5];
	if (scriptBlock(name) != NO_BLOCK) return style - 4;
	requestScriptBlock(name);
	return 0;
}

int fightBlock(const char* clip) {
	if (!clip || clip[0] != 'F' || strncmp(clip, "Fight", 5) ||
	    clip[5] < 'B' || clip[5] > 'D' || clip[6] != '_') return NO_BLOCK;
	return scriptBlock(gyms[clip[5] - 'B']);
}

void serviceScriptBlocks() {
	for (int i = 0; i < SCRIPT_COUNT; ++i) {
		auto& r = s_requests[i];
		if (!r.file[0] || validBlock(SCRIPT_BASE + i)) continue;
		init();
		if (!s_clips) return;
		anim_source::Directory dir{};
		auto* reader = anim_source::openArchive(r.file, dir);
		if (reader) install(SCRIPT_BASE + i, reader, dir);
		else dropRequest(i);
		return;
	}
}

static void dropRequest(int i) {
	if (s_greeting==&s_requests[i]) s_greeting=nullptr;
	s_requests[i] = {};
	auto& b = s_blocks[SCRIPT_BASE + i];
	if (!b.reader) return;
	for (int j = 0; j < mem::budget::MAX_ANIM_CLIPS; ++j) {
		Clip& c = s_clips[j];
		if (!c.used || c.block != SCRIPT_BASE + i) continue;
		// An active player still owns the bytes. Detach from the reusable ID.
		if (c.refs) c.block = 0xff;
		else evict(c);
	}
	anim_source::close(b.reader);
	mem::free(b.dir);
	b = {};
}

void removeScriptBlock(const char* name) {
	if (!name) return;
	const uint32_t h = sa_hash::fnv1a(name);
	for (int i = 0; i < SCRIPT_COUNT; ++i)
		if (s_requests[i].file[0] && s_requests[i].hash == h) dropRequest(i);
}

void clearScriptBlocks() {
	for (int i = 0; i < SCRIPT_COUNT; ++i) dropRequest(i);
}

// Least-recently-used unreferenced clip, or nullptr.
static Clip* lruVictim() {
	Clip* best = nullptr;
	for (int i = 0; i < mem::budget::MAX_ANIM_CLIPS; i++) {
		Clip& c = s_clips[i];
		if (!c.used) continue;
		if (!c.refs && !c.pinned && (!best || c.lastUse < best->lastUse)) best = &c;
	}
	return best;
}

void trim(uint32_t budget) {
	while (s_bytes > budget) {
		Clip* v = lruVictim();
		if (!v) break;
		evict(*v);
	}
}

Clip* acquire(int block, const char* name) {
	if (!s_clips || !name || !validBlock(block)) return nullptr;
	const uint32_t h = sa_hash::fnv1a(name);
	Clip* hit = nullptr;
	for (int i = 0; i < mem::budget::MAX_ANIM_CLIPS; i++) {
		Clip& c = s_clips[i];
		if (!c.used) continue;
		if (c.block == block && c.hash == h) hit = &c;
	}
	if (hit) {
		hit->refs++;
		hit->lastUse = ++s_clock;
		return hit;
	}
	const DirRef* d = lookup(block, h);
	if (!d) return nullptr;
	trim(mem::budget::ANIM_CACHE_BYTES > d->size ? mem::budget::ANIM_CACHE_BYTES - d->size : 0);
	if (s_numClips >= mem::budget::MAX_ANIM_CLIPS) {
		Clip* v = lruVictim();
		if (!v) return nullptr;
		evict(*v);
	}
	void* data = mem::alloc(d->size, mem::TAG_ANIM);
	while (!data) {   // heap pressure: give back cached clips before failing
		Clip* v = lruVictim();
		if (!v) break;
		evict(*v);
		data = mem::alloc(d->size, mem::TAG_ANIM);
	}
	if (!data) return nullptr;
	if (!readAt(s_blocks[block], d->offset, data, d->size)) {
		mem::free(data);
		return nullptr;
	}
	Clip* c = nullptr;
	for (int i = 0; i < mem::budget::MAX_ANIM_CLIPS; i++)
		if (!s_clips[i].used) { c = &s_clips[i]; break; }
	if (!c) { mem::free(data); return nullptr; }
	s_numClips++;
	c->hash = h;
	c->size = d->size;
	c->lastUse = ++s_clock;
	c->refs = 1;
	c->block = (uint8_t)block;
	c->pinned = 0;
	c->used = 1;
	c->data = data;
	s_bytes += d->size;
	return c;
}

void release(Clip* c) {
	if (!c || !c->refs) return;
	--c->refs;
	if (!c->refs && c->block == 0xff) evict(*c);
}

bool pin(int block, const char* name) {
	if (block >= SCRIPT_BASE) return false;
	Clip* c = acquire(block, name);
	if (!c) return false;
	c->pinned = 1;
	c->refs--;   // the pin is the permanent reference
	return true;
}

bool matches(anim::Clip clip,const char* name) {
	if (!clip || !name || !*name || !s_clips) return false;
	for (int i=0;i<mem::budget::MAX_ANIM_CLIPS;i++) {
		const auto& c=s_clips[i];
		if (c.used && c.data==clip.data) return c.hash==sa_hash::fnv1a(name);
	}
	return false;
}

anim::Clip entry(const Clip* c) { return { c ? c->data : nullptr }; }
uint32_t residentBytes() { return s_bytes; }
int residentClips() { return s_numClips; }

}
