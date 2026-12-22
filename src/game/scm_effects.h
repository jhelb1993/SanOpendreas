#pragma once
#include "game/scm_objects.h"
#include <math.h>
#include <stdint.h>
#include <string.h>

namespace scm {

// gta-reversed AngledRect::IsPointWithin. AB is one edge. The parameter
// named "angle" in sa.json is a signed width, positive to the left of AB.
// Unnormalised projections avoid division and square roots for ordinary tests.
struct AngledArea {
	float x,y,dx,dy,width,lengthSq,sideSq;
	float low,high;
	bool useZ;

	AngledArea(float ax,float ay,float az,float bx,float by,float bz,float w,bool xyz)
		: x(ax), y(ay), dx(bx-ax), dy(by-ay), width(w), lengthSq(dx*dx+dy*dy),
		  sideSq(w*w*lengthSq), low(az<bz ? az : bz), high(az<bz ? bz : az), useZ(xyz) {}
	bool valid() const {
		return lengthSq>0 && isfinite(lengthSq) && isfinite(sideSq) &&
		       (!useZ || (isfinite(low) && isfinite(high)));
	}
	bool contains(float px,float py,float pz) const {
		if (useZ && !(pz>=low && pz<=high)) return false;
		const float rx=px-x, ry=py-y;
		const float along=rx*dx+ry*dy, side=dx*ry-dy*rx;
		return lengthSq>0 && along>=0 && along<=lengthSq &&
		       (width<0 ? side<=0 : side>=0) && side*side<=sideSq;
	}
};

struct FireRegion {
	float x,y,z,a,b,c;
	bool sphere;
	const AngledArea* angled = nullptr;
	bool contains(float px,float py,float pz) const {
		if (angled) return angled->contains(px,py,pz);
		if (sphere) {
			const float dx=x-px, dy=y-py, dz=z-pz;
			return a>=0 && dx*dx+dy*dy+dz*dz<=a*a;
		}
		return ((px>=x && px<=a) || (px>=a && px<=x)) &&
		       ((py>=y && py<=b) || (py>=b && py<=y)) &&
		       ((pz>=z && pz<=c) || (pz>=c && pz<=z));
	}
};

// CFireManager and CTheScripts particle handles. The low five bits select
// a slot, the serial prevents stale scripts from controlling its next user.
struct WorldEffects {
	enum Kind : uint8_t { Free, Fire, Flame, Smoke, Water, Spark, Dust, Oil };
	struct Slot {
		float x, y, z;
		int handle;
		int16_t owner; // positive actor handle, negative vehicle handle, zero for a fixed fire
		uint16_t burnMs;
		uint16_t remaining, spread;
		uint8_t area, depth, size, generations;
		Kind kind;
		bool playing, unbounded, scriptChild;
		bool scriptedFire() const { return kind==Fire && (handle || scriptChild); }
	};
	static constexpr int Count = 16;
	struct Corona { float x,y,z,size; uint8_t r,g,b; };
	struct Binding {
		Parent parent;
		int owner, bone;
		float offset[3], direction[3], drift[3];
	};
	struct Puff {
		enum Type : uint8_t { Smoke, Spray, Stain, Bird, Fragment };
		Corona sprite;
		float velocity[3];
		uint16_t life, duration;
		uint8_t alpha, area;
		Type type;
	};
	struct Shadow { Corona sprite; float angle; uint8_t alpha, texture; };
	struct Fade { Corona sprite; uint8_t alpha, area; };
	Binding bindings[Count]{};
	Puff puffs[8]{};
	// Deferred player effects. Vehicle IDs are resident pool slots, not SCM handles.
	struct Charge {
		float x,y,z;
		int vehicle;
		uint8_t area;
		bool active;
	};
	Charge charges[4]{};
	bool addCharge(float x,float y,float z,int vehicle,uint8_t area) {
		for (auto& c:charges) if (!c.active) {
			c={x,y,z,vehicle,area,true};
			return true;
		}
		return false;
	}
	void forgetVehicle(int id) {
		if (id>=0) for (auto& c:charges) if (c.vehicle==id) c={};
	}
	// CBreakManager: reuse free effect slots, never displace a mission effect.
	void fragments(const float* pos,int area,int intensity) {
		static constexpr int8_t dir[][2]={{4,1},{-3,3},{-1,-4},{3,-3},{-4,-1},{1,4}};
		const int power=intensity<1 ? 1 : intensity>4 ? 4 : intensity;
		int n=0;
		for (auto& p:puffs) if (!p.life) {
			p={};
			p.type=Puff::Fragment;
			p.area=area;
			p.life=p.duration=450+power*60+25*n;
			p.sprite={pos[0],pos[1],pos[2]+.15f,.065f+.025f*(n%3),182,161,131};
			p.velocity[0]=dir[n][0]*(.3f+.12f*power);
			p.velocity[1]=dir[n][1]*(.3f+.12f*power);
			p.velocity[2]=2.f+.4f*power+.3f*(n%3);
			if (++n==power+2) break;
		}
	}
	void flash(const float* a,const float* b,uint8_t area) {
		const float dx=b[0]-a[0],dy=b[1]-a[1],dz=b[2]-a[2];
		const float length=sqrtf(dx*dx+dy*dy+dz*dz);
		const float scale=length>.001f ? .65f/length : 0;
		int n=0;
		for (auto& p:puffs) if (!p.life) {
			p={};
			const float k=n*scale;
			p.sprite={a[0]+dx*k,a[1]+dy*k,a[2]+dz*k,n ? .34f : .65f,255,220,92};
			p.alpha=255;
			p.life=p.duration=120;
			p.area=area;
			if (++n==2 || !scale) break;
		}
	}
	// CExplosion::TestForExplosionInArea is independent of render settings.
	struct Explosion {
		float x,y,z;
		int type;
		uint16_t life;
		uint8_t area;
	};
	Explosion explosions[8]{};
	void recordExplosion(float x,float y,float z,int type,uint8_t area) {
		auto* slot=explosions;
		for (auto& e:explosions) if (e.life<slot->life) slot=&e;
		*slot={x,y,z,type,400,area};
	}
	Shadow shadows[4]{};
	Fade fades[8]{};
	uint8_t shadowCount = 0, fadeCount = 0;
	Corona coronas[8]{};
	uint8_t coronaCount = 0;
	Slot slots[Count * 2]{};
	uint32_t serial = 0, clock = 0;
	uint8_t limit = 3, drawn = 0;

	void reset() {
		for (auto& s : slots) s = {};
		for (auto& c:charges) c={};
		for (auto& e:explosions) e={};
		for (auto& p : puffs) p = {};
		for (auto& c : fades) c = {};
		shadowCount = fadeCount = 0;
		limit = 3;
		coronaCount = drawn = clock = 0;
	}
	Slot* find(int h, bool fire) {
		auto& s = slots[h & 31];
		return h > 0 && s.handle == h && (s.kind == Fire) == fire ? &s : nullptr;
	}
	Slot* allocate(Kind kind, float x, float y, float z, uint8_t area) {
		const int base = kind == Fire ? 0 : Count;
		for (int i = base; i < base + Count; ++i) {
			auto& s = slots[i];
			if (s.kind != Free) continue;
			if (++serial > 0x3ffffff) serial = 1;
			s = {};
			if (base) bindings[i-Count] = {};
			s.kind = kind;
			s.handle = int(serial << 5) | i;
			s.x = x; s.y = y; s.z = z; s.area = area;
			return &s;
		}
		return nullptr;
	}
	int start(float x, float y, float z, uint8_t area, int generations, int size) {
		auto* s = allocate(Fire,x,y,z,area);
		if (!s) return 0;
		s->size = size > 2 ? 2 : size > 0 ? size : 0;
		// CFireManager::StartScriptFire caps the requested byte at ignition.
		s->generations = uint8_t(generations) < limit ? uint8_t(generations) : limit;
		s->spread = s->generations ? 1500 : 0;
		s->playing = true;
		return s->handle;
	}
	Slot* attached(int owner) {
		for (int i=0; i<Count; ++i)
			if (slots[i].playing && slots[i].owner==owner) return &slots[i];
		return nullptr;
	}
	void detach(int owner) {
		for (int i=0; i<Count; ++i) {
			auto& s=slots[i];
			if (s.owner!=owner) continue;
			if (!s.handle) s={};
			else { s.owner=0; s.playing=false; }
		}
	}
	bool hasFlame(const AngledArea& region,int area) const {
		for (const auto& s : slots) {
			if (s.area!=area || (s.kind!=Fire && s.kind!=Flame)) continue;
			if ((s.playing || (s.kind==Flame && s.remaining)) && region.contains(s.x,s.y,s.z)) return true;
		}
		return false;
	}
	int count(const FireRegion& r,int area) const {
		int n=0;
		for (int i=0; i<Count; ++i) {
			const auto& s=slots[i];
			if (s.playing && s.area==area && r.contains(s.x,s.y,s.z)) ++n;
		}
		return n;
	}
	void clearFires(bool release) {
		// CFireManager::RemoveAllScriptFires skips ordinary and released fires.
		for (auto& s : slots) if (s.scriptedFire()) {
			if (!release || !s.playing) s = {};
			else {
				s.handle = 0;
				s.scriptChild = false;
				if (!s.remaining) s.remaining = 3000;
			}
		}
	}
	void extinguish(float x, float y, float z, float radius, int area) {
		if (radius < 0) return;
		for (auto& s : slots) if (s.kind == Fire && s.playing && s.area == area) {
			const float dx = x-s.x, dy = y-s.y, dz = z-s.z;
			if (dx*dx + dy*dy + dz*dz <= radius*radius) {
				if (!s.handle) s = {};
				else { s.playing = false; s.spread = 0; }
			}
		}
	}
	int create(char* name, float x, float y, float z, uint8_t area, bool unbounded) {
		if (!*name) return 0;
		for (char* c = name; *c; ++c) if (*c >= 'A' && *c <= 'Z') *c += 'a'-'A';
		const Kind kind = strstr(name,"oil_puddle") || strstr(name,"oilpool") || strstr(name,"oilslick") ? Oil :
		                  strstr(name,"smoke") || strstr(name,"vent") || strstr(name,"gas") || strstr(name,"exhale") ? Smoke :
		                  strstr(name,"fire") || strstr(name,"flame") || strstr(name,"explosion") ? Flame :
		                  strstr(name,"water") || strstr(name,"splash") || strstr(name,"spray") ? Water :
		                  strstr(name,"spark") || strstr(name,"flash") || strstr(name,"light") ? Spark : Dust;
		auto* s = allocate(kind,x,y,z,area);
		if (!s) return 0;
		s->unbounded = unbounded;
		return s->handle;
	}
	// ARM9 and the standalone VM keep the low-cost fixed spread schedule.
	static bool fixedSpread(Slot& s,uint32_t ms,float& x,float& y,float&) {
		if (s.spread>ms) { s.spread-=ms; return false; }
		(s.depth & 1 ? y : x)+=1.4f;
		return true;
	}
	void tick(uint32_t ms,bool groundHandled=false) {
		for (auto& e:explosions) e.life=e.life>ms ? e.life-ms : 0;
		// Repeated draw calls refresh the same slots in submission order.
		for (unsigned i=fadeCount; i<8; ++i) {
			auto& a=fades[i].alpha;
			a = a > ms ? a-ms : 0;
		}
		shadowCount = fadeCount = coronaCount = 0;
		for (auto& p : puffs) if (p.life) {
			if (ms >= p.life) { p.life=0; continue; }
			p.life -= ms;
			const float dt = ms*.001f;
			p.sprite.x += p.velocity[0]*dt;
			p.sprite.y += p.velocity[1]*dt;
			p.sprite.z += p.velocity[2]*dt;
			if (p.type==Puff::Spray || p.type==Puff::Fragment) p.velocity[2]-=9.81f*dt;
		}
		clock += ms;
		uint16_t pending = 0;
		for (int i = 0; i < Count*2; ++i) {
			auto& s = slots[i];
			if (groundHandled && s.kind==Fire && !s.owner) continue;
			if (s.remaining) {
				if (s.remaining > ms) s.remaining -= ms;
				else if (s.handle) s.remaining = 0;
				else { s = {}; continue; }
			}
			if (s.spread && s.depth<s.generations && i<Count) pending |= 1u << i;
		}
		// Spawn after ticking so children never inherit their parent's elapsed time.
		for (int i = 0; pending; ++i, pending >>= 1) if (pending & 1) {
			auto& s = slots[i];
			float x=s.x,y=s.y,z=s.z;
			if (!fixedSpread(s,ms,x,y,z)) continue;
			s.spread=0;
			auto* child = allocate(Fire,x,y,z,s.area);
			if (!child) break;
			child->handle = 0;
			child->playing = true;
			child->size = s.size;
			child->depth = s.depth + 1;
			child->remaining = 4500;
			child->generations = s.generations;
			child->spread = child->depth < child->generations ? 1500 : 0;
		}
	}
};

} // namespace scm
