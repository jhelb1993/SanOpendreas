#pragma once

#include <math.h>
#include <stdint.h>

namespace scm {

// CTaskComplexFollowFootsteps. Eighth-metre points match the pedestrian
// graph. Retain turns while a follower is still walking to an older point.
struct FootFollow {
	struct Point { int16_t x,y,z; };
	static constexpr unsigned Capacity=8;
	Point trail[Capacity];
	uint8_t head, count;
	int8_t side;
	uint8_t pace;
	uint16_t sideMs, replanMs;

	static int16_t pack(float v) {
		return int16_t(fminf(32767.f,fmaxf(-32768.f,roundf(v*8.f))));
	}
	void record(float x,float y,float z) {
		Point next{pack(x),pack(y),pack(z)};
		if (count) {
			const auto& last=trail[(head+count-1)%Capacity];
			const float dx=next.x-last.x, dy=next.y-last.y, dz=next.z-last.z;
			const float d2=dx*dx+dy*dy+dz*dz;
			if (d2<64) return;
			if (d2>16*16*64) count=0; // target warped
		}
		if (count==Capacity) pop();
		trail[(head+count)%Capacity]=next;
		++count;
	}
	void pop() { head=(head+1)%Capacity; --count; }
	void next(float x,float y,float z,bool flat,float& tx,float& ty,float& tz) {
		record(tx,ty,tz);
		while (count>1) {
			const auto& p=trail[head];
			const float dx=p.x*.125f-x, dy=p.y*.125f-y;
			if (dx*dx+dy*dy>.45f*.45f || (!flat && fabsf(p.z*.125f-z)>1.5f)) {
				tx=p.x*.125f; ty=p.y*.125f; tz=p.z*.125f;
				return;
			}
			pop();
		}
	}
	// Hysteresis keeps a runner from changing clips on every stride.
	int speed(float d2,float leaderSpeed,bool alongside) const {
		if (alongside && (leaderSpeed>4.6f || d2>64.f)) return 7;
		if (alongside && leaderSpeed>(pace>=6 ? 1.8f : 2.4f)) return 6;
		return d2>(pace>=6 ? 5.f : 16.f) ? 6 : 4;
	}
};

// CTaskComplexGoToCar. Project onto the nearest accessible face of the
// vehicle in local space. Include pedestrian clearance in the footprint.
inline void carApproach(float& x,float& y,const float* lo,const float* hi) {
	const float left=lo[0]-.65f,right=hi[0]+.65f,back=lo[1]-.65f,front=hi[1]+.65f;
	if (x>left && x<right && y>back && y<front) {
		if (fminf(x-left,right-x)<fminf(y-back,front-y)) x=x-left<right-x ? left : right;
		else y=y-back<front-y ? back : front;
	} else {
		x=fminf(right,fmaxf(left,x));
		y=fminf(front,fmaxf(back,y));
	}
}

} // namespace scm
