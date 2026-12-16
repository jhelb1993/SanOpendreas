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

	// Keep a constant near-plane clearance, independent of the shot length.
	void shorten(float hit) {
		const float dx=eye[0]-target[0], dy=eye[1]-target[1], dz=eye[2]-target[2];
		const float length=sqrtf(dx*dx+dy*dy+dz*dz);
		if (!(length>.02f) || !(hit>=0 && hit<=1)) return;
		const float t=fmaxf(.02f/length, hit-.15f/length);
		for (int k=0;k<3;++k) eye[k]=target[k]+(eye[k]-target[k])*t;
	}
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
		if (enabled) sampleAt(elapsed, out);
	}
	void sampleAt(uint32_t ms, float* out) const {
		if (ms >= duration) {
			for (int i = 0; i < N; ++i) out[i] = to[i];
			return;
		}
		float t = (float)ms / duration;
		if (ease) t = t*t*(3.f-2.f*t);
		for (int i = 0; i < N; ++i) out[i] = from[i] + (to[i]-from[i])*t;
	}
};

// Deterministic camera motion without consuming gameplay random numbers.
// Sample two independent axes at the script clock, even with frame skip.
inline void cameraShake(unsigned pattern, uint32_t elapsed, uint32_t duration,
                        float amplitude, float& yaw, float& pitch, float& roll) {
	if (elapsed>=duration || !(amplitude>0)) return;
	const float gain=amplitude*(1.f-(float)elapsed/duration);
	auto noise=[&](unsigned period, unsigned seed) {
		const unsigned i=elapsed/period;
		const float t=float(elapsed%period)/period;
		auto value=[&](unsigned n) {
			unsigned x=(n+seed)*0x9e3779b9u;
			x=(x^(x>>16))*0x85ebca6bu;
			return float(x>>16)/32768.f-1.f;
		};
		return value(i)+(value(i+1)-value(i))*t*t*(3.f-2.f*t);
	};
	constexpr unsigned periods[]={95,170,65,42};
	const unsigned period=periods[pattern&3];
	const float x=noise(period,17)*gain, y=noise(period+13,73)*gain;
	yaw+=x*(pattern==2 ? .003f : .012f);
	pitch+=y*(pattern==1 ? .005f : .014f);
	if (pattern==1 || pattern==3) roll+=x*.28f;
}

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
	float upOffset[3]{};
	// CCamera::SetCamPositionForFixedMode. Project world up + offset onto
	// the plane perpendicular to the sight line. DS uses degrees of roll.
	void point(const float* target) {
		rig = {};
		move = {};
		track = {};
		pendingEye = false;
		pointing = true;
		for (int i=0;i<3;++i) fixed.target[i]=target[i];
		fixed.roll=0;
		if (!positioned || (!upOffset[0] && !upOffset[1] && upOffset[2]>=-1.f)) return;
		const float x=target[0]-fixed.eye[0], y=target[1]-fixed.eye[1], z=target[2]-fixed.eye[2];
		const float xy=x*x+y*y;
		if (xy<1.e-8f) return;
		const float right=(upOffset[0]*y-upOffset[1]*x)*sqrtf(xy+z*z);
		const float up=(1.f+upOffset[2])*xy-z*(x*upOffset[0]+y*upOffset[1]);
		if (right || up) fixed.roll=atan2f(right,up)*57.29578f;
	}
	bool positioned = false, pendingEye = false, pointing = false, cinema = false, bumper = false;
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
		pendingEye = false;
		move.tick(ms);
		track.tick(ms);
		zoom.tick(ms);
		remaining = ms < remaining ? remaining-ms : 0;
	}
	void apply(CameraView& view, bool beforePosition = false) const {
		if (rig.active()) {
			for (int i = 0; i < 3; ++i) {
				view.eye[i] = mounted.eye[i];
				view.target[i] = mounted.target[i];
			}
			view.roll = mounted.roll;
		} else if (pointing) {
			const auto& shot = beforePosition && pendingEye ? mounted : fixed;
			view.roll = shot.roll;
			for (int i = 0; i < 3; ++i) {
				if (positioned) view.eye[i] = shot.eye[i];
				view.target[i] = shot.target[i];
			}
		}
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
		// Independent script channels override only their part of a live blend.
		move.sample(view.eye);
		track.sample(view.target);
		zoom.sample(&view.fov);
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
