#pragma once
#include "game/scm_objects.h"

namespace scm {
struct Host;

// CTheScripts script searchlights. Keep only four active cones on DS.
struct Searchlights {
	struct Point {
		float x,y,z;
		Point operator+(Point b) const { return {x+b.x,y+b.y,z+b.z}; }
		Point operator-(Point b) const { return {x-b.x,y-b.y,z-b.z}; }
		Point operator*(float s) const { return {x*s,y*s,z*s}; }
		float dot(Point b) const { return x*b.x+y*b.y+z*b.z; }
		bool valid() const { return fabsf(x)<32768 && fabsf(y)<32768 && fabsf(z)<32768; }
	};
	struct Light {
		int handle, vehicle, target, area;
		Parent tracking;
		bool sweeping, clip, ground, surface;
		int tower, housing, bulb;
		float fraction;
		Point normal,spot;
		Point end() const { return origin+(aim-origin)*fraction; }
		float endRadius() const { return nearRadius+(farRadius-nearRadius)*fraction; }
		void resolve(Host& host);
		Point offset, origin, aim, goal, other;
		float nearRadius, farRadius, speed;
		bool contains(Point p) const {
			const Point axis=aim-origin, delta=p-origin;
			const float depth=delta.dot(axis), length2=axis.dot(axis);
			if (length2<.0001f || depth<0 || depth>length2*fraction) return false;
			const float t=depth/length2;
			const Point radial=delta-axis*t;
			const float r=nearRadius+(farRadius-nearRadius)*t;
			return radial.dot(radial)<=r*r;
		}
		bool mount(Host& host);
		void tick(Host& host, unsigned ms);
	};
	Light slots[4]{};
	uint16_t serial=0;
	Light* get(int h) {
		if (h>0) for (auto& l:slots) if (l.handle==h) return &l;
		return nullptr;
	}
	int create(Host& host,int vehicle,Point start,Point aim,float nearRadius,float farRadius);
	void remove(Parent kind,int h) {
		for (auto& l:slots) if (l.handle) {
			if ((kind==Parent::Car && l.vehicle==h) ||
			    (kind==Parent::Object && (l.tower==h || l.housing==h || l.bulb==h))) l={};
			else if (kind==l.tracking && l.target==h) { l.tracking=Parent::None; l.goal=l.aim; }
		}
	}
	void reset() { for (auto& l:slots) l={}; }
};
}
