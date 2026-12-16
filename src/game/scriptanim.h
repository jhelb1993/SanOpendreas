#pragma once

#include "game/anim.h"

namespace scm { struct Animation; }

namespace scriptanim {

// Body, upper-body and facial associations are allocated only while playing.
struct State;
struct Track {
	State* state;
	State* face;
	State* upper;
	int16_t headYaw, headPitch;
	void turnHead(const anim::Skeleton* skel, s32* world) const;
	bool active() const { return state || face || upper; }
	void stopBody();
	void stopFace();
	void stopDuck();
	void stop();
	bool play(const anim::Skeleton* skel, const scm::Animation& request);
	void advance(int ticks, const anim::Skeleton* skel = nullptr);
	float command(int op, const char* name, float value);
	bool interruptible() const;
	bool fullWeight() const;
	// Caller supplies one spare slot for the scripted association.
	void blend(const anim::Skeleton* skel, anim::Local** poses, s32* weights, int n, s32* world);
};

}
