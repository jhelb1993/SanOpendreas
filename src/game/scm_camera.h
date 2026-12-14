#pragma once

#include "game/scm_objects.h"
#include <math.h>
#include <stdint.h>

namespace scm {

// CCamera script controls. SCM uses a horizontal field of view in degrees.
// The normal DS projection is 60 degrees vertically at 4:3.
struct CameraView {
	static constexpr float DefaultFov = 75.17818f;
	float eye[3]{}, target[3]{}, fov = DefaultFov, roll = 0;
};

template<int N>
struct CameraTrack {
	float from[N], to[N];
	uint32_t elapsed, duration;
	bool enabled, ease, persist;

	bool running() const { return enabled && elapsed < duration; }
	void start(int ms, bool smooth) {
		elapsed = 0;
		duration = ms > 0 ? ms : 0;
		enabled = true;
		ease = smooth;
	}
	void tick(uint32_t ms) {
		if (!enabled || !ms) return;
		// Make even a very short move's final sample available for one frame.
		if (!running()) enabled = persist;
		else elapsed += ms < duration - elapsed ? ms : duration - elapsed;
	}
	void sample(float* out) const {
		if (!enabled) return;
		if (!running()) {
			for (int i = 0; i < N; ++i) out[i] = to[i];
			return;
		}
		float t = (float)elapsed / duration;
		if (ease) t = t*t*(3.f-2.f*t);
		for (int i = 0; i < N; ++i) out[i] = from[i] + (to[i]-from[i])*t;
	}
};

// Either an entity-relative eye or a fixed eye with a moving target.
// Store handles only. World entities can disappear between VM updates.
struct CameraRig {
	Parent mount = Parent::None, aim = Parent::None;
	int owner = 0, target = 0;
	float offset[3]{}, forward[3]{}, tilt = 0;

	bool active() const { return mount != Parent::None || aim != Parent::None; }
	bool references(Parent kind, int handle) const {
		return (mount == kind && owner == handle) || (aim == kind && target == handle);
	}
};

struct ScriptCamera {
	CameraRig rig{};
	CameraView mounted{};
	CameraTrack<3> move{}, track{};
	CameraTrack<1> zoom{};
	CameraView fixed{}, previous{};
	bool positioned = false, pointing = false, cinema = false, bumper = false;
	static constexpr uint32_t ReturnMs = 500;
	uint32_t remaining = 0, blendMs = ReturnMs, nextMs = ReturnMs;
	float stop = 0, nextStop = 0;
	void beginBlend(const CameraView& from) {
		previous=from;
		remaining=blendMs=nextMs;
		stop=nextStop;
		nextMs=ReturnMs;
		nextStop=0;
	}

	bool active() const { return rig.active() || pointing || move.enabled || track.enabled || zoom.enabled || remaining; }
	void resetTracks() {
		move = {};
		track = {};
		zoom = {};
		remaining = 0;
	}
	void tick(uint32_t ms) {
		move.tick(ms);
		track.tick(ms);
		zoom.tick(ms);
		remaining = ms < remaining ? remaining-ms : 0;
	}
	void apply(CameraView& view) const {
		if (rig.active()) {
			for (int i = 0; i < 3; ++i) {
				view.eye[i] = mounted.eye[i];
				view.target[i] = mounted.target[i];
			}
			view.roll = mounted.roll;
		} else if (pointing) {
			for (int i = 0; i < 3; ++i) {
				if (positioned) view.eye[i] = fixed.eye[i];
				view.target[i] = fixed.target[i];
			}
		}
		move.sample(view.eye);
		track.sample(view.target);
		zoom.sample(&view.fov);
		if (remaining) {
			float t = (float)remaining / blendMs;
			// Linear motion followed by constant deceleration over the final fraction.
			if (stop>0) t=(t<stop ? t*t/stop : 2*t-stop)/(2-stop);
			for (int i = 0; i < 3; ++i) {
				view.eye[i] += (previous.eye[i]-view.eye[i])*t;
				view.target[i] += (previous.target[i]-view.target[i])*t;
			}
			view.fov += (previous.fov-view.fov)*t;
			view.roll += (previous.roll-view.roll)*t;
		}
	}
	void restore(CameraView game) {
		apply(game);
		ScriptCamera fresh{};
		fresh.nextMs=nextMs;
		fresh.nextStop=nextStop;
		fresh.beginBlend(game);
		*this=fresh;
	}
};

} // namespace scm
