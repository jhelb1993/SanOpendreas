#include "game/pedanim.h"

#include <string.h>
#ifdef ARM9
#include <stddef.h>
#include "backend/ped_render.h"
#endif

#include "engine/hash.h"
#include "game/animstore.h"
#include "game/scriptanim.h"
#include "mem/mem.h"

namespace pedanim {

static constexpr float BLEND_OUT_PER_TICK = 8.0f / 60.0f;

static int pedBlock() {
	static int s_block = animstore::NO_BLOCK;
	if (s_block == animstore::NO_BLOCK) s_block = animstore::findBlock("ped");
	return s_block;
}

bool exists(const char* name) { return name && name[0] && animstore::hasClip(pedBlock(), name); }

static void kill(Slot& sl) {
	animstore::release(sl.clip);
	sl.clip = nullptr;
	sl.alive = 0;
	sl.weight = 0.0f;
	sl.hash = 0;
}

void reset(Set& s) {
	for (Slot& sl : s.slots) kill(sl);
	s.rootX = s.rootY = 0.0f;
}

static int findSlot(const Set& s, uint32_t h) {
	for (int i = 0; i < SLOTS; i++)
		if (s.slots[i].alive && s.slots[i].hash == h) return i;
	return -1;
}

static bool play(Slot& sl, const anim::Skeleton* skel, const char* name) {
	const int fight = animstore::fightBlock(name);
	const int b = fight == animstore::NO_BLOCK ? pedBlock() : fight;
	if (!skel || !animstore::hasClip(b, name)) return false;
	animstore::Clip* c = animstore::acquire(b, name);
	if (c && anim::play(sl.anim, skel, animstore::entry(c))) {
		animstore::release(sl.clip);
		sl.clip = c;
		return true;
	}
	animstore::release(c);
	return false;
}

void pose(Set& s, const anim::Skeleton* skel, const cj::Clip* clips, int n, int dt60, bool inPlace) {
	uint8_t keep[SLOTS] = {};
	for (int i = 0; i < n; i++) {
		const cj::Clip& c = clips[i];
		if (!c.name || c.weight <= 0.0f) continue;
		const uint32_t h = sa_hash::fnv1a(c.name);
		int k = findSlot(s, h);
		if (k < 0) {
			for (int j = 0; j < SLOTS && k < 0; j++)
				if (!s.slots[j].alive) k = j;
			if (k < 0) {
				for (int j = 0; j < SLOTS; j++)
					if (!keep[j] && (k < 0 || s.slots[j].weight < s.slots[k].weight)) k = j;
				if (k < 0) continue;
			}
			if (!play(s.slots[k], skel, c.name)) continue;
			s.slots[k].hash = h;
			s.slots[k].alive = 1;
		}
		Slot& sl = s.slots[k];
		sl.weight = c.weight;
		sl.gesture = false;
		sl.anim.loop = c.loop ? 1 : 0;
		sl.anim.extractRoot = c.extract || inPlace;
		sl.movesPed = c.extract && !inPlace;
		if (c.restart || c.sync) {
			int32_t t = (int32_t)(c.phase * (float)sl.anim.duration + 0.5f);
			if (t < 0) t = 0;
			if (t > sl.anim.duration) t = sl.anim.duration;
			if (c.restart || t + 1 < sl.anim.time || t > sl.anim.time + 1) anim::setTime(sl.anim, t);
		}
		keep[k] = 1;
	}
	for (int i = 0; i < SLOTS; i++) {
		Slot& sl = s.slots[i];
		if (!sl.alive || keep[i]) continue;
		sl.weight -= BLEND_OUT_PER_TICK * (float)dt60;
		if (sl.weight <= 0.0f) kill(sl);
	}
}

bool gesture(Set& s, const anim::Skeleton* skel, const char* idle, const char* name, bool loop, int dt60) {
	const cj::Clip clips[] = {
		{idle, 1.f, true, false, false, false, 0.f},
		{name, 1.f, loop, false, false, false, 0.f}
	};
	pose(s, skel, clips, 2, dt60);
	const int slot = findSlot(s, sa_hash::fnv1a(name));
	if (slot < 0) return false;
	s.slots[slot].gesture = true;
	return playing(s, idle);
}

float phase(const Set& s, const char* name) {
	const int k = findSlot(s, sa_hash::fnv1a(name));
	return k < 0 ? -1.0f : anim::phase(s.slots[k].anim);
}

bool ended(const Set& s, const char* name) {
	const int k = findSlot(s, sa_hash::fnv1a(name));
	if (k < 0) return false;
	const anim::Player& p = s.slots[k].anim;
	return !p.loop && p.time >= p.duration;
}

bool playing(const Set& s, const char* name) { return findSlot(s, sa_hash::fnv1a(name)) >= 0; }

int time(const Set& s, const char* name) {
	const int k = findSlot(s, sa_hash::fnv1a(name));
	return k < 0 ? -1 : (int)s.slots[k].anim.time;
}

// cj::advance: weighted root deltas, the end key closes a looping seam
void advance(Set& s, const anim::Skeleton* skel, int dt60) {
	s.rootX = s.rootY = 0.0f;
	if (!skel) return;
	float dx = 0, dy = 0, wsum = 0;
	for (Slot& sl : s.slots) {
		if (!sl.alive) continue;
		s32 before[3], after[3], end[3];
		const int32_t t0 = sl.anim.time;
		const bool take = sl.movesPed && sl.weight > 0.0f && anim::rootTranslation(sl.anim, skel, t0, before);
		const bool wrapped = anim::advance(sl.anim, dt60);
		if (!take || !anim::rootTranslation(sl.anim, skel, sl.anim.time, after)) continue;
		s32 ddx = after[0] - before[0], ddy = after[1] - before[1];
		if (wrapped && sl.anim.loop && anim::rootEndTranslation(sl.anim, skel, end)) {
			ddx += end[0];
			ddy += end[1];
		}
		dx += sl.weight * (float)ddx;
		dy += sl.weight * (float)ddy;
		wsum += sl.weight;
	}
	if (wsum > 1.0f) {
		dx /= wsum;
		dy /= wsum;
	}
	s.rootX = dx / 4096.0f;
	s.rootY = dy / 4096.0f;
}

void evaluate(Set& s, const anim::Skeleton* skel, s32* world, scriptanim::Track* track) {
	mem::Scratch scratch;
	const bool scripted = track && track->active();
	anim::Local* ptrs[SLOTS + 1];
	s32 w[SLOTS + 1];
	int n = 0;
	if (!scripted || !track->fullWeight()) {
		unsigned mask = ~0u, count = 0;
#ifdef ARM9
		static_assert(SLOTS == 4 && offsetof(Slot, alive) == offsetof(Slot, weight) + 4);
		const uint64_t active = pedAnimWeights(&s.slots[0].weight, sizeof(Slot), w);
		mask = unsigned(active);
		count = active >> 32;
#endif
		if (mask == ~0u) {
			// Portable path and unusually large weights outside the Q12 fast path.
			mask = 0;
			for (int i = 0; i < SLOTS; ++i) {
				const Slot& sl = s.slots[i];
				if (!sl.alive || sl.weight <= 0.0f) continue;
				mask |= 1u << i;
				w[count++] = (s32)(sl.weight * 4096.0f + 0.5f);
			}
		}
		auto* locals = count ? (anim::Local*)scratch.alloc(sizeof(anim::Local) * count * skel->numBones) : nullptr;
		// IDLE_chat, endchat and the argument gesture have no root or legs.
		// Do not blend the DFF bind transform into the actor as they fade.
		unsigned gestures = 0;
		int index = 0;
		while (locals && mask) {
			const unsigned slot = __builtin_ctz(mask);
			Slot& sl = s.slots[slot];
			mask &= mask - 1;
			const s32 weight = w[index++];
			if (sl.gesture) {
				gestures |= 1u << slot;
				continue;
			}
			w[n] = weight;
			ptrs[n] = locals + n * skel->numBones;
			anim::sampleLocal(skel, sl.anim, ptrs[n]);
			++n;
		}
		while (gestures && n) {
			Slot& sl = s.slots[__builtin_ctz(gestures)];
			gestures &= gestures - 1;
			anim::overlayRotations(skel, sl.anim, ptrs, n, int(sl.weight * 4096.f + .5f));
		}
	}
	if (scripted) track->blend(skel, ptrs, w, n, world);
	else anim::blendWorld(skel, ptrs, w, n, world);
}

static Set* s_cur;
static const anim::Skeleton* s_curSkel;
static int s_curDt = 1;

void bind(Set* s, const anim::Skeleton* skel, int dt60) {
	s_cur = s;
	s_curSkel = skel;
	s_curDt = dt60;
}
void apiPose(const cj::Clip* clips, int n) { if (s_cur) pose(*s_cur, s_curSkel, clips, n, s_curDt); }
float apiPhase(const char* name) { return s_cur ? phase(*s_cur, name) : -1.0f; }
bool apiEnded(const char* name) { return s_cur && ended(*s_cur, name); }

}
