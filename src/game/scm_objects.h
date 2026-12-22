#pragma once

#include "game/scm_rules.h"
#include <math.h>

namespace scm {

// CObject subset. Keep the basis in SA coordinates for both SCM offsets
// and the renderer. Each row is a local axis in the parent frame.
struct ObjectPose {
	float pos[3], heading, basis[3][3];

	void rotate(float x, float y, float z) {
		heading = z;
		constexpr float rad = 0.01745329252f;
		const float sx = sinf(x*rad), cx = cosf(x*rad), sy = sinf(y*rad), cy = cosf(y*rad);
		const float sz = sinf(z*rad), cz = cosf(z*rad);
		const float right[3] = { cz*cy, sz*cy, -sy };
		const float forward[3] = { cz*sy*sx - sz*cx, sz*sy*sx + cz*cx, cy*sx };
		const float up[3] = { cz*sy*cx + sz*sx, sz*sy*cx - cz*sx, cy*cx };
		for (int i = 0; i < 3; ++i) {
			basis[0][i] = right[i]; basis[1][i] = forward[i]; basis[2][i] = up[i];
		}
	}
	// CQuaternion in x,y,z,w order. The local axes here are rows.
	bool setQuaternion(float x, float y, float z, float w) {
		const float norm = x*x + y*y + z*z + w*w;
		if (!isfinite(norm) || norm < 1.e-12f) return false;
		const float s = 2.f / norm;
		basis[0][0] = 1 - s*(y*y + z*z);
		basis[0][1] = s*(x*y + w*z);
		basis[0][2] = s*(x*z - w*y);
		basis[1][0] = s*(x*y - w*z);
		basis[1][1] = 1 - s*(x*x + z*z);
		basis[1][2] = s*(y*z + w*x);
		basis[2][0] = s*(x*z + w*y);
		basis[2][1] = s*(y*z - w*x);
		basis[2][2] = 1 - s*(x*x + y*y);
		updateHeading();
		return true;
	}
	void quaternion(float (&q)[4]) const {
		const float trace = basis[0][0] + basis[1][1] + basis[2][2];
		if (trace > 0) {
			q[3] = .5f * sqrtf(1 + trace);
			const float s = .25f / q[3];
			q[0] = (basis[1][2] - basis[2][1])*s;
			q[1] = (basis[2][0] - basis[0][2])*s;
			q[2] = (basis[0][1] - basis[1][0])*s;
		} else {
			// Choose the largest component near a half turn, where w can vanish.
			int i = basis[1][1] > basis[0][0] ? 1 : 0;
			if (basis[2][2] > basis[i][i]) i = 2;
			const int j = (i+1)%3, k = (i+2)%3;
			q[i] = .5f * sqrtf(1 + basis[i][i] - basis[j][j] - basis[k][k]);
			const float s = .25f / q[i];
			q[j] = (basis[i][j] + basis[j][i])*s;
			q[k] = (basis[i][k] + basis[k][i])*s;
			q[3] = (basis[j][k] - basis[k][j])*s;
		}
	}
	void compose(const ObjectPose& parent, const ObjectPose& local) {
		for (int j = 0; j < 3; ++j) {
			auto project = [&](const float* v) {
				return v[0]*parent.basis[0][j] + v[1]*parent.basis[1][j] + v[2]*parent.basis[2][j];
			};
			pos[j] = parent.pos[j] + project(local.pos);
			for (int i = 0; i < 3; ++i) basis[i][j] = project(local.basis[i]);
		}
		updateHeading();
	}
	void updateHeading() {
		heading = atan2f(-basis[1][0], basis[1][1]) * 57.29577951f;
		if (heading < 0) heading += 360;
	}
};

enum class Parent : uint8_t { None, Car, Char, Object, Hook };

struct AreaBox {
	float lo[3],hi[3];
	bool overlaps(float x,float y,float z,float r=0,float height=0) const {
		return x+r>=lo[0] && x-r<=hi[0] && y+r>=lo[1] && y-r<=hi[1] &&
		       z+height>=lo[2] && z-height<=hi[2];
	}
	bool intersects(const AreaBox& b) const {
		for (int i=0;i<3;++i) if (hi[i]<b.lo[i] || lo[i]>b.hi[i]) return false;
		return true;
	}
};

struct Object : ObjectPose {
	float spawn[3];
	bool locked, door, uprooted;
	// Clip time in thousandths of a 60 Hz tick. The host owns the clip.
	struct {
		uint32_t hash;
		int32_t time, end;
		float speed;
		bool hold, loop;
	} anim;
	uint8_t detail, lod; // handles of the paired script objects
	uint8_t holdNode, holdFlags; // CTaskSimpleHoldEntity ped node and bone flags
	int model, area, health;
	float mass, turnMass, scale;
	int ignoredCar;
	float velocity[3], angular[3]; // metres and degrees per second
	static constexpr uint16_t RemovalMs = 400;
	uint16_t removal;
	uint16_t unusedMs; // 01C4 grace period, independent of explicit fade-out
	uint8_t hand; // 0 for ordinary attachments, 1 primary, 2 secondary
	bool stealable, targetable;
	EntityRules rules;
	bool used, mission, released, visible, collision, dynamic, frozen, record, attractorsDisabled;
	bool collided, damaged, breakable, dirty;
	bool drawLast, scorched, mapOwner;
	uint8_t cause; // SCM damage type + 1, zero if cleared
	Parent parent;
	int parentHandle;
	ObjectPose local;

	void rotate(float x, float y, float z) {
		ObjectPose::rotate(x, y, z);
		dirty = true;
	}
	void rest() {
		dynamic=false;
		for (float& v:velocity) v=0;
		stopTurning();
		dirty=true;
	}
	void setDynamic(bool active) {
		if (parent!=Parent::None || !health || removal) return;
		uprooted=active;
		if (!active) rest();
		else dynamic=dirty=true;
	}
	void setMotion(bool spin,bool add,float x,float y,float z) {
		if (parent!=Parent::None || !health || removal) return;
		float* target=spin ? angular : velocity;
		if (add) { x+=target[0]; y+=target[1]; z+=target[2]; }
		if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return;
		target[0]=x; target[1]=y; target[2]=z;
		if (x || y || z) dynamic=dirty=true;
	}
	void stopTurning() { angular[0] = angular[1] = angular[2] = 0; }
	void turn(float dt) {
		if (!angular[0] && !angular[1] && !angular[2]) return;
		ObjectPose delta{}, local = *this;
		delta.rotate(angular[0]*dt, angular[1]*dt, angular[2]*dt);
		for (int i=0; i<3; ++i) {
			delta.pos[i] = pos[i];
			local.pos[i] = 0;
		}
		compose(delta,local);
		dirty = true;
	}
	void detach() {
		hand = 0;
		parent = Parent::None;
		parentHandle = 0;
		dirty = true;
	}
	void setHealth(int value) {
		if (value < health) damaged = true;
		health = value > 0 ? value : 0;
	}
	void hit(int amount, uint16_t kind, int type, bool byPlayer) {
		if (!used || health <= 0 || amount <= 0 || !rules.allows(kind, byPlayer)) return;
		setHealth(health - amount);
		cause = (unsigned)type <= Fall ? type + 1 : 0;
		dirty = true;
	}
	bool matchesCause(int type) const {
		return (unsigned)type <= Fall && cause == type + 1;
	}
	void impact(float speed, bool byPlayer=false, int type=UnknownDamage) {
		if (!collision || removal || !health) return;
		if (record) collided = true;
		if (breakable && speed > 5)
			hit(speed >= 100 ? health : int(speed * 10), EntityRules::Collision, type, byPlayer);
	}
};

struct ObjectPool {
	static constexpr int Capacity = 16;
	Object slots[Capacity];
	Object* get(int h) {
		return h > 0 && h <= Capacity && slots[h-1].used ? &slots[h-1] : nullptr;
	}
	Object* held(int actor, int hand) {
		for (auto& o : slots)
			if (o.used && o.parent == Parent::Char && o.parentHandle == actor && o.hand == hand) return &o;
		return nullptr;
	}
	int stealableNear(float x, float y, float z, float radius, int area) const {
		if (!(radius >= 0)) return -1;
		int found = -1;
		float best = radius*radius;
		for (int i=0; i<Capacity; ++i) {
			const auto& o = slots[i];
			if (!o.used || !o.stealable || !o.health || o.removal || o.parent != Parent::None ||
			    (o.area != area && o.area != 13)) continue;
			const float dx=x-o.pos[0], dy=y-o.pos[1], dz=z-o.pos[2];
			const float d = dx*dx+dy*dy+dz*dz;
			if (d <= best) { best = d; found = i+1; }
		}
		return found;
	}
	void unlinkLods(int h) {
		auto* o = get(h);
		if (!o) return;
		if (auto* hd = get(o->detail)) hd->lod = 0;
		if (auto* low = get(o->lod)) low->detail = 0;
		o->lod = o->detail = 0;
	}
	void connectLods(int hd, int low) {
		if (hd == low || !get(hd) || !get(low)) return;
		unlinkLods(hd);
		unlinkLods(low);
		get(hd)->lod = low;
		get(low)->detail = hd;
	}
	void detachChildren(Parent type, int handle) {
		for (auto& o : slots) {
			if (!o.used) continue;
			if (type == Parent::Car && o.ignoredCar == handle) o.ignoredCar = 0;
			if (o.parent == type && o.parentHandle == handle) o.detach();
		}
	}
	bool unowned(int h) const {
		const auto& o = slots[h-1];
		if (!o.used || !o.released || o.mapOwner || o.parent != Parent::None) return false;
		for (const auto& child : slots)
			if (child.used && child.parent == Parent::Object && child.parentHandle == h) return false;
		return true;
	}
	bool disposable(int h) const {
		if (!unowned(h)) return false;
		const auto& o=slots[h-1];
		const int pair=o.detail ? o.detail : o.lod;
		return !pair || unowned(pair);
	}
	int available() const {
		int released = 0;
		for (int i = 0; i < Capacity; ++i) {
			if (!slots[i].used) return i+1;
			if (disposable(i+1) && (!released || slots[i].unusedMs > slots[released-1].unusedMs))
				released = i+1;
		}
		return released;
	}
	void blast(float x, float y, float z, float radius, float amount, int area, bool byPlayer) {
		if (!(radius > 0 && amount > 0)) return;
		for (auto& o : slots) {
			if (!o.used || !o.health || (o.area != area && o.area != 13)) continue;
			const float dx = o.pos[0]-x, dy = o.pos[1]-y, dz = o.pos[2]-z;
			const float d2 = dx*dx + dy*dy + dz*dz;
			if (d2 >= radius*radius) continue;
			const float loss = amount * (1.f - sqrtf(d2) / radius);
			o.hit(loss >= o.health ? o.health : int(loss), EntityRules::Explosion, Blast, byPlayer);
			if (!o.health || (!o.dynamic && !o.uprooted) || o.frozen || o.locked || o.parent != Parent::None ||
			    !o.rules.allows(EntityRules::Explosion, byPlayer) || d2 < .0001f) continue;
			// CPhysical::ApplyMoveForce / ApplyTurnForce. Approximate contact
			// half a metre below the centre for the DS point-body simulation.
			o.dynamic=o.dirty=true;
			const float impulse = loss / sqrtf(d2);
			const float kick = impulse / fmaxf(o.mass, 1.f);
			o.velocity[0] += dx*kick;
			o.velocity[1] += dy*kick;
			o.velocity[2] += dz*kick;
			const float twist = .5f*impulse*57.29577951f / fmaxf(o.turnMass, 1.f);
			o.angular[0] += dy*twist;
			o.angular[1] -= dx*twist;
		}
	}
	const Object* closest(int model, float x, float y, float z, float radius, int area, bool smashedOnly = false) const {
		const Object* found = nullptr;
		float best = radius * radius;
		for (const auto& o : slots) {
			if (!o.used || (smashedOnly && o.health) || o.model != model || (o.area != area && o.area != 13)) continue;
			const float dx = x-o.pos[0], dy = y-o.pos[1], dz = z-o.pos[2];
			const float d = dx*dx + dy*dy + dz*dz;
			if (d <= best) { found = &o; best = d; }
		}
		return found;
	}
};

} // namespace scm
