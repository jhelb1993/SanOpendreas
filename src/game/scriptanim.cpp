#include "game/scriptanim.h"
#include "backend/math.h"

#include "engine/hash.h"
#include "game/animstore.h"
#include "game/scm_vm.h"
#include "mem/mem.h"

namespace scriptanim {

struct State {
	anim::Player player;
	animstore::Clip* clip;
	uint32_t hash;
	int task, remaining, speed, fraction, weight, blend, seatMs;
	bool paused, hold, finished, lockX, lockY, lockZ, partial;
};

static void release(State*& state) {
	if (!state) return;
	animstore::release(state->clip);
	mem::free(state);
	state = nullptr;
}

void Track::stopDuck() {
	if (state && (state->task == 0x04EB || state->task == 0x05C5)) release(state);
}

void Track::stopBody() { release(state); }
void Track::stopFace() { release(face); }
void Track::stop() {
	stopBody();
	release(upper);
	stopFace();
}

static bool playLayer(State*& state, const anim::Skeleton* skel, const scm::Animation& request) {
	if (!skel || !skel->nodes || skel->numBones > anim::MAX_NODES) return false;
	const int block = animstore::scriptBlock(request.block);
	auto* clip = animstore::acquire(block, request.name);
	if (!clip) return false;
	if (!state) state = (State*)mem::zalloc(sizeof(State), mem::TAG_ANIM);
	if (!state || !anim::play(state->player, skel, animstore::entry(clip))) {
		animstore::release(clip);
		if (state && !state->clip) release(state);
		return false;
	}
	auto& s = *state;
	animstore::release(s.clip);
	s.clip = clip;
	s.hash = sa_hash::fnv1a(request.name);
	s.task = request.task;
	// Generic PLAY_ANIM can request the same rootless gestures as TASK_CHAT.
	const int root = s.player.rootNode;
	s.partial = s.task == 0x0729 || s.task == 0x0677 || s.task == 0x0A1D ||
	            (root >= 0 && !s.player.nodeSeq[root]);
	s.player.loop = request.loop;
	s.lockX = request.lockX;
	s.lockY = request.lockY;
	s.lockZ = request.task == 0x088A && !request.disableLockZ;
	s.hold = request.hold;
	s.paused = s.finished = false;
	s.speed = 256;
	s.fraction = 0;
	s.remaining = request.ms < 0 ? -1 : (int)(((int64_t)request.ms * 60 + 999) / 1000);
	// TASK_SIT_DOWN times only the seated loop, not the entrance clip.
	if (request.task==0x06B0 && s.hash==sa_hash::fnv1a("SEAT_down")) {
		s.seatMs=request.ms;
		s.remaining=-1;
	}
	s.blend = request.blend > 0 && request.blend < 60 ? 1 + (int)(request.blend * 4095 / 60) : 4096;
	s.weight = s.blend;
	return true;
}

bool Track::play(const anim::Skeleton* skel, const scm::Animation& request) {
	if (request.disableForce && !interruptible()) return false;
	// Damage reactions share the masked layer without stealing an explicit secondary task.
	if (request.task == 0x0946 && upper && upper->task != 0x0946) return false;
	if (request.task != 0x0A1A && request.task != 0x0946) return playLayer(request.task == 0x0967 ? face : state, skel, request);
	if (!playLayer(upper, skel, request)) {
		// Only the opening recoil of the resident fall, masked above the pelvis.
		// This avoids a second permanent clip on a 4 MB DS.
		if (request.task!=0x0946 || !playLayer(upper,skel,
		    {"KO_skid_front","ped",0x0946,180,20,false,true,true,false,false,false})) return false;
	}
	// TASK_PLAY_ANIM_SECONDARY only affects the spine (tag 2) and its children.
	// Mask sequences once at binding, leaving pelvis and leg motion untouched.
	for (int i = 0; i < skel->numBones; ++i) {
		int n = i;
		while (n >= 0 && skel->nodes[n].boneId != 2) n = skel->nodes[n].parent;
		if (n < 0) upper->player.nodeSeq[i] = {};
	}
	return true;
}

bool Track::fullWeight() const { return state && !state->partial && state->weight == 4096; }

bool Track::interruptible() const { return !state || state->task != 0x0812 || state->finished; }

static void advanceLayer(State*& state, int ticks, const anim::Skeleton* skel) {
	if (!state || ticks <= 0) return;
	auto& s = *state;
	if (s.weight < 4096) {
		s.weight += s.blend * ticks;
		if (s.weight > 4096) s.weight = 4096;
	}
	if (s.paused || s.finished) return;
	if (s.remaining >= 0) {
		if (ticks > s.remaining) ticks = s.remaining;
		s.remaining -= ticks;
	}
	s.fraction += s.speed * ticks;
	anim::advance(s.player, s.fraction >> 8);
	s.fraction &= 255;
	if (s.remaining && (s.player.loop || s.player.time < s.player.duration || s.task == 0x05C4)) return;
	if (s.task==0x06B0) {
		if (s.hash==sa_hash::fnv1a("SEAT_down") && s.seatMs!=0 &&
		    playLayer(state,skel,{"SEAT_idle","ped",0x06B0,s.seatMs,8,true,true,true,false,false,false})) return;
		if (s.hash!=sa_hash::fnv1a("SEAT_up") &&
		    playLayer(state,skel,{"SEAT_up","ped",0x06B0,-1,8,false,true,true,false,false,false})) return;
	}
	if (s.task == 0x0729 && s.hash == sa_hash::fnv1a("phone_in") &&
	    playLayer(state, skel, {"phone_talk", "ped", 0x0729, -1, 8, true, true, true, false, false, false})) return;
	if (s.hold) s.finished = true;
	else release(state);
}

void Track::advance(int ticks, const anim::Skeleton* skel) {
	advanceLayer(state, ticks, skel);
	advanceLayer(upper, ticks, skel);
	advanceLayer(face, ticks, skel);
}

float Track::command(int op, const char* name, float value) {
	if (op == 0x062E && value == 0x0A1A) return upper && upper->task == 0x0A1A && !upper->finished ? 1 : 7;
	if (op == 0x062E && value == 0x0967) return face ? 1 : 7;
	if (op == 0x062E) return state && (float)state->task == value && !state->finished ? 1 : 7;
	if (!name) return 0;
	const uint32_t hash = sa_hash::fnv1a(name);
	State* layer = face && face->hash == hash ? face : upper && upper->hash == hash ? upper : state;
	// Phase zero is a valid first frame. The host only falls back to
	// locomotion for a missing association.
	if (!layer || layer->hash != hash) return op == 0x0613 ? -1.f : 0.f;
	auto& s = *layer;
	switch (op) {
	case 0x0611: return 1;
	case 0x0613:
		if (!s.player.duration || s.player.time >= s.player.duration) return anim::phase(s.player);
		return (s.player.time + s.fraction / 256.f) / s.player.duration;
	case 0x061A: return (s.player.duration * 1000.0f) / 60.0f;
	case 0x0612: s.paused = value == 0; break;
	case 0x0393: s.speed = !(value > 0) ? 0 : value >= 16 ? 4096 : (int)(value * 256); break;
	case 0x0614: {
		const int end = s.player.duration * 256;
		const int at = !(value > 0) ? 0 : value >= 1 ? end : int(value * end + .5f);
		anim::setTime(s.player, at >> 8);
		s.fraction = at & 255;
		s.finished = false;
		break;
	}
	}
	return 0;
}

// CPedIK::LookInDirection. Rotate the head subtree about its pivot in
// model space after pose composition, preserving facial animation.
void Track::turnHead(const anim::Skeleton* skel, s32* world) const {
	int head = 0;
	while (head < skel->numBones && skel->nodes[head].boneId != 5) ++head;
	if (head == skel->numBones) return;
	s32 sn, cs, sp, cp;
	math_backend::sincosFixed(headYaw, sn, cs);
	math_backend::sincosFixed(headPitch, sp, cp);
	using math_backend::multiplyFixed;
	const s32 x = world[12 * head + 9], y = world[12 * head + 10], z = world[12 * head + 11];
	for (int i = head; i < skel->numBones; ++i) {
		int parent = i;
		while (parent > head) parent = skel->nodes[parent].parent;
		if (parent != head) continue;
		s32* row = world + 12 * i;
		for (int k = 0; k < 4; ++k, row += 3) {
			const s32 px = k == 3 ? x : 0, py = k == 3 ? y : 0;
			const s32 dx = row[0] - px;
			s32 dy = row[1] - py;
			if (headPitch) {
				const s32 pz = k == 3 ? z : 0, dz = row[2] - pz;
				row[2] = pz + multiplyFixed(dy, sp) + multiplyFixed(dz, cp);
				dy = multiplyFixed(dy, cp) - multiplyFixed(dz, sp);
			}
			row[0] = px + multiplyFixed(dx, cs) - multiplyFixed(dy, sn);
			row[1] = py + multiplyFixed(dx, sn) + multiplyFixed(dy, cs);
		}
	}
}

void Track::blend(const anim::Skeleton* skel, anim::Local** poses, s32* weights, int n, s32* world) {
	mem::Scratch scratch;
	const bool body = state && !state->partial;
	auto* local = (body || !n) ? (anim::Local*)scratch.alloc(skel->numBones * sizeof(anim::Local)) : nullptr;
	if (local && body) {
		anim::sampleLocal(skel, state->player, local);
		const int root = state->player.rootNode;
		if (root >= 0 && root < skel->numBones) {
			if (state->lockX) local[root].t[0] = skel->bonePos[root * 3];
			if (state->lockZ) local[root].t[2] = skel->bonePos[root * 3 + 2];
			if (state->lockY) local[root].t[1] = skel->bonePos[root * 3 + 1];
		}
		const int w = state->weight;
		if (w == 4096) n = 0;
		for (int i = 0; i < n; ++i) weights[i] = weights[i] * (4096 - w) >> 12;
		poses[n] = local;
		weights[n++] = w;
	}
	if (!n && local && active()) {
		anim::sampleLocal(skel, (state ? state : face ? face : upper)->player, local);
		poses[n] = local;
		weights[n++] = 4096;
	}
	if (state && state->partial) anim::overlayRotations(skel, state->player, poses, n);
	if (upper) anim::overlayRotations(skel, upper->player, poses, n, upper->weight);
	if (face) anim::overlayRotations(skel, face->player, poses, n);
	anim::blendWorld(skel, poses, weights, n, world);
}

}
