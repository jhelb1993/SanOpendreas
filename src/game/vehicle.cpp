#include "game/vehicle_damage.h"
#include "game/pursuit.h"
#include "game/contact_log.h"
#include "game/dispatch.h"
#include "game/contact_geometry.h"
#include "game/particles.h"
#include "game/vehicle_environment.h"
#include "game/weather.h"
#include "game/vehicle.h"
#include "game/tuning.h"
#include "game/workshop.h"
#include "platform/input.h"

#include <initializer_list>
#include <stddef.h>
#include <float.h>
#include <math.h>
#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "backend/agent_proximity.h"
#include "backend/traffic_ai.h"
#include "backend/lighting.h"
#include "assets/texture.h"
#include "audio/audioengine.h"
#include "audio/aevehicleaudio.h"
#include "game/collision.h"
#include "game/cutscene.h"
#include "game/debugopts.h"
#include "game/hud/chud.h"
#include "game/missions.h"
#include "game/vigilante.h"
#include "game/peds.h"
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_TRAFFICTEST)
namespace peds { int debugImpact(const veh::Vehicle&); }
#endif
#include "game/peddata.h"
#include "game/player.h"
#include "game/sfx.h"
#include "game/scm_host.h"
#include "game/skidmarks.h"
#include "game/timecycle.h"
#include "game/trig.h"
#include "game/vehicledata.h"
#include "game/zones.h"
#include "game/vehicleint.h"
#include "game/vehiclemodel.h"
#include "game/waterlevel.h"
#include "game/weaponmodel.h"
#include "game/world.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/timing.h"
#include "render/gxlist.h"
#include "render/sky.h"

namespace veh {

using namespace vehmdl;

static constexpr float ACTIVE_RANGE = 10.0f;          // m from the player: the collision near list covers it
static constexpr int VIEW_SLOT = 11, BODY_SLOT = 10;   // matrix stack (map 13, overlay 12, CJ 14..30)
static constexpr float DOOR_OPEN_ANGLE = 1.25f;       // CDoor m_fOpenAngle ~ 0.4 PI

Car g_cars[MAX];

struct Debris { bool used; int8_t model; uint8_t part; float pos[3], r[9], vel[3], w[3], life; };
static Debris s_debris[8];
struct Fx { bool used; float pos[3], t; };
static Fx s_fx[4];
static Stats s_stats;
static Dispatch response;
void cancelMedicalCall(int ped) {
	if (response.incident == -(ped+1)) response.ready(0);
}

// ---- vector helpers (floats: damage, drawing, the player side) -----------------
static inline float dot(const float* a, const float* b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }
static inline void cross(const float* a, const float* b, float* o) {
	const float x = a[1] * b[2] - a[2] * b[1], y = a[2] * b[0] - a[0] * b[2], z = a[0] * b[1] - a[1] * b[0];
	o[0] = x; o[1] = y; o[2] = z;
}
static inline void madd(float* o, const float* a, float s) { o[0] += a[0] * s; o[1] += a[1] * s; o[2] += a[2] * s; }
static inline float len(const float* a) { return sqrtf(dot(a, a)); }
static inline void normalise(float* a) {
	const float l = len(a);
	if (l > 1e-6f) { a[0] /= l; a[1] /= l; a[2] /= l; }
}
static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static inline float frand(float a, float b) { return a + (b - a) * (float)(rand() & 1023) * (1.0f / 1023.0f); }

const Stats& stats() { return s_stats; }
Vehicle* get(int id) { return (unsigned)id < MAX && g_cars[id].v.status != STATUS_FREE ? &g_cars[id].v : nullptr; }
int count() {
	int n = 0;
	for (const Car& c : g_cars) n += c.v.status != STATUS_FREE;
	return n;
}

bool isRemote(int id) { return id == 441 || id == 464 || id == 465 || id == 501 || id == 564 || id == 594; }

static Class classOf(const vehdata::Info& h) {
	switch (h.type) {
	case vehdata::VEH_BIKE: case vehdata::VEH_BMX: return CLS_BIKE;
	case vehdata::VEH_BOAT: return CLS_BOAT;
	case vehdata::VEH_HELI: case vehdata::VEH_FHELI: return CLS_HELI;
	case vehdata::VEH_PLANE: case vehdata::VEH_FPLANE: return h.extKind == vehdata::EXT_BOAT ? CLS_BOAT : CLS_PLANE;
	case vehdata::VEH_TRAIN: return CLS_TRAIN;
	default: return CLS_AUTOMOBILE;
	}
}

void toWorld(const Vehicle& v, const float l[3], float w[3]) {
	for (int k = 0; k < 3; k++) w[k] = v.pos[k] + l[0] * v.right[k] + l[1] * v.fwd[k] + l[2] * v.up[k];
}
static void dirToWorld(const Vehicle& v, const float l[3], float w[3]) {
	for (int k = 0; k < 3; k++) w[k] = l[0] * v.right[k] + l[1] * v.fwd[k] + l[2] * v.up[k];
}
void toLocal(const Vehicle& v, const float w[3], float l[3]) {
	const float d[3] = { w[0] - v.pos[0], w[1] - v.pos[1], w[2] - v.pos[2] };
	l[0] = dot(d, v.right);
	l[1] = dot(d, v.fwd);
	l[2] = dot(d, v.up);
}
float heading(const Vehicle& v) { return trig::atan2(-v.fwd[0], v.fwd[1]); }

// bike lean: model space rotation about the forward axis through the ground line
static float leanPivot(const Car& c) {
	const Model* m = vehmdl::get(c.v.model);
	return m ? m->wheelPos[WHEEL_RL][2] - m->wheelRadius[1] : 0.0f;
}
void attachMatrix(const Vehicle& v, const float l[3], float ox, float oy, float oz, s32 out[12]) {
	float right[3], up[3], w[3];
	const float* rows[3] = { v.right, v.fwd, v.up };
	if (v.cls == CLS_BIKE && v.lean != 0.0f) {
		const int id = (int)((const Car*)&v - g_cars);   // Car::v is the first member
		const float zg = leanPivot(g_cars[id]);
		// the axes and the point turn about (0, y, zg) with the body
		const float s = sinf(v.lean), c = cosf(v.lean), dz = l[2] - zg;
		for (int k = 0; k < 3; k++) {
			right[k] = v.right[k] * c - v.up[k] * s;
			up[k] = v.right[k] * s + v.up[k] * c;
		}
		const float lx = l[0] * c + dz * s, lz = -l[0] * s + dz * c + zg;
		for (int k = 0; k < 3; k++) w[k] = v.pos[k] + lx * v.right[k] + l[1] * v.fwd[k] + lz * v.up[k];
		rows[0] = right;
		rows[2] = up;
	} else {
		toWorld(v, l, w);
	}
	for (int r = 0; r < 3; r++) {
		out[r * 3] = (s32)(rows[r][0] * 4096.0f);
		out[r * 3 + 1] = (s32)(rows[r][2] * 4096.0f);
		out[r * 3 + 2] = (s32)(-rows[r][1] * 4096.0f);
	}
	out[9] = (s32)((w[0] - ox) * 4096.0f);
	out[10] = (s32)((w[2] - oz) * 4096.0f);
	out[11] = (s32)(-(w[1] - oy) * 4096.0f);
}

// ---- pool -------------------------------------------------------------------------
int spawn(int vehIndex, float x, float y, float z, float hdg, int colour, const char* cutsceneModel) {
	int id = -1;
	for (int i = 0; i < MAX && id < 0; i++)
		if (g_cars[i].v.status == STATUS_FREE) id = i;
	if (id < 0 || !vehdata::spawnable(vehIndex)) return -1;
	Car& c = g_cars[id];
	c = {};
	if (!vehdata::read(vehIndex, c.h)) return -1;
	Vehicle& v = c.v;
	v.model = (int8_t)vehmdl::request(vehIndex, cutsceneModel);
	if (v.model < 0) return -1;
	v.status = STATUS_PHYSICS;
	v.scriptAlpha=255;
	v.scriptThrottle=-1;
	v.type = c.h.type;
	v.cls = classOf(c.h);
	v.vehIndex = (int16_t)vehIndex;
	v.modelId = c.h.modelId;
	// CREATE_CAR and APPLY_FORCE_TO_CAR may share a tick before model upload.
	const float kt=c.h.turnMass>1.f ? c.h.mass/c.h.turnMass : 1.f;
	c.k.kTurn=fx::fromFloat(kt>100.f ? 100.f : kt);
	// CVehicle::SetDriver consumes the patrol car bonus once per spawn.
	v.freebies = !cutsceneModel && isPatrolCar(v.modelId);
	// Equip factory hydraulic geometry too so lowriders are usable without a mod shop.
	if (v.cls==CLS_AUTOMOBILE && (c.h.handlingFlags & 0x30000) && !(c.h.handlingFlags & 0x40000))
		v.mods.setHydraulics(true);
	// Original scenes can stage cars inside an IPL interior (PROLOG1 uses area 14).
	if (cutsceneModel) v.area = world::area();
	else v.extras = scm_host::vm().extras().take(v.modelId);
	v.pos[0] = x; v.pos[1] = y; v.pos[2] = z;
	const float s = sinf(hdg), co = cosf(hdg);
	v.fwd[0] = -s; v.fwd[1] = co; v.fwd[2] = 0.0f;
	v.right[0] = co; v.right[1] = s; v.right[2] = 0.0f;
	v.up[0] = 0.0f; v.up[1] = 0.0f; v.up[2] = 1.0f;
	v.health = 1000.0f;
	v.gear = 1;
	v.handbrake = true;
	const int nc = c.h.numColours ? c.h.numColours : 1;
	const int pick = colour >= 0 ? colour % nc : rand() % nc;
	v.colourCount = c.h.numColours;
	v.colPrim = c.h.colours[pick][0];
	v.colSec = c.h.colours[pick][1];
	pull(c);
	c.gear = 1;
	c.aiTraction = fx::ONE;
	c.inertia2 = fx::ONE;
	c.track = -1;
	c.roadFrom = c.roadTo = c.roadNext = -1;
	v.audio = cutsceneModel ? -1 : aeveh::create(v.modelId);
	hud::log("spawn %.12s #%d cls %d", c.h.model, id, v.cls);
	return id;
}

// CCheat::VehicleCheat-style spawn in front of CJ (boats: the nearest water,
// trains: the nearest track; CJ is moved next to them), side on. Cars and
// bikes look for a clear spot first: a floor near CJ's level, no wall, box or
// other vehicle where the body goes (a car spawned into a wall or on a kerb
// edge wedged itself and never moved).
int spawnInFront(int index) {
	player::State& p = player::g;
	const uint8_t t = vehdata::type(index);
	const bool plane = t == vehdata::VEH_PLANE || t == vehdata::VEH_FPLANE;
	const bool heli = t == vehdata::VEH_HELI || t == vehdata::VEH_FHELI;
	const float d = plane ? 14.0f : heli || t == vehdata::VEH_TRAIN ? 10.0f : t == vehdata::VEH_BOAT ? 8.0f : 6.0f;
	const float hdg = p.heading + 1.5708f;
	float x = p.x - sinf(p.heading) * d, y = p.y + cosf(p.heading) * d, z = p.z + 1.0f;
	float sx, sy, sz;
	if (spawnPoint(index, x, y, sx, sy, sz)) {
		if ((sx - x) * (sx - x) + (sy - y) * (sy - y) > 25.0f) {
			p.x = sx + 6.0f; p.y = sy; p.z = sz + 2.0f;   // next to it; the collision streams in first
			player::placeOnGround();
		}
		return spawn(index, sx, sy, sz + 0.5f, hdg);
	}
	if (plane || heli || !col::available()) return spawn(index, x, y, z, hdg);
	const float half = t == vehdata::VEH_BIKE || t == vehdata::VEH_BMX ? 1.0f : 2.4f;
	const float ax = -sinf(hdg), ay = cosf(hdg);   // the body's long axis
	static const float k_turn[] = { 0.0f, 0.45f, -0.45f, 0.9f, -0.9f, 3.1416f, 2.5f, -2.5f };
	for (float dist : { d, d + 2.5f, d - 1.5f }) {
		for (float turn : k_turn) {
			const float a = p.heading + turn;
			const float cx = p.x - sinf(a) * dist, cy = p.y + cosf(a) * dist;
			col::Hit h;
			if (!col::groundAt(cx, cy, p.z + 1.5f, p.z - 3.0f, h)) continue;
			bool clear = true;
			for (float k = -1.0f; k <= 1.0f && clear; k += 1.0f) {
				float qx = cx + ax * half * k, qy = cy + ay * half * k;
				col::Hit g;
				// both ends on a floor at about the same height, nothing solid at body height
				if (!col::groundAt(qx, qy, h.z + 1.0f, h.z - 1.0f, g) || fabsf(g.z - h.z) > 0.6f) clear = false;
				else if (col::pushSphere(qx, qy, h.z + 1.1f, 0.75f)) clear = false;
			}
			for (const Car& o : g_cars) {
				if (!clear || o.v.status == STATUS_FREE) continue;
				const float ox = o.v.pos[0] - cx, oy = o.v.pos[1] - cy;
				if (ox * ox + oy * oy < 5.0f * 5.0f) clear = false;
			}
			if (clear) return spawn(index, cx, cy, h.z + 0.5f, a + 1.5708f);
		}
	}
	return spawn(index, x, y, z, hdg);
}

int findCarriage(int engine,int number) {
	for (int i=0; i<MAX; ++i)
		if (g_cars[i].v.status != STATUS_FREE && g_cars[i].locomotive == engine+1 &&
		    g_cars[i].carriageNumber == number) return i;
	return -1;
}

int trainHead(int id) {
	const auto* v=get(id);
	if (!v || v->cls!=CLS_TRAIN) return -1;
	return g_cars[id].locomotive ? g_cars[id].locomotive-1 : id;
}

int lastCoach(int id) {
	int last=0;
	for (const auto& c : g_cars)
		if (c.v.status!=STATUS_FREE && c.locomotive==id+1 && c.carriageNumber>last) last=c.carriageNumber;
	return last;
}

void anchorBoat(int id, bool on) {
	auto* v=get(id);
	if (!v || v->cls!=CLS_BOAT) return;
	auto& c=g_cars[id];
	c.anchored=on;
	c.pad={};
	c.fakePhysics=0;
	if (on) c.speedFwd=c.gas=c.steer=c.rawSteer=0;
	v->asleep=false;
	if (on) {
		c.move=c.turn={};
		v->speedFwd=0;
		for (auto& speed : v->moveSpeed) speed=0;
	}
}

void linkCarriage(int id,int engine,int number) {
	auto& c=g_cars[id];
	c.locomotive=engine+1;
	c.carriageNumber=number;
	c.train.reverse=g_cars[engine].train.reverse;
	c.trainType=g_cars[engine].trainType;
	c.track=g_cars[engine].track;
	c.trackDist=g_cars[engine].trackDist;
	c.trackSpeed=g_cars[engine].trackSpeed;
}

void remove(int id) {
	if (!get(id)) return;
	player::forgetCrimeVictim(-1-id);
	for (auto& other:g_cars) if (other.passTarget==id+1) other.passTarget=0;
	if (response.incident == id+1) response.ready(0);
	if (workshop().car==id) closeWorkshop();
	contacts::recent.forget(contacts::car(id));
	Car& c = g_cars[id];
	if (c.v.cls == CLS_TRAIN) {
		for (int child=0; child<MAX; ++child)
			if (g_cars[child].v.status != STATUS_FREE && g_cars[child].locomotive == id+1)
				remove(child);
	}
	scm_host::vehicleRemoved(id);
	missions::vehicleRemoved(id);
	if (c.v.npcDriver) s_stats.removed++;
	if (player::vehicleId() == id) player::leaveVehicleNow();
	aeveh::destroy(c.v.audio);
	vehmdl::release(c.v.model);
	for (Debris& d : s_debris)
		if (d.used && d.model == c.v.model) d.used = false;
	c.v.status = STATUS_FREE;
	c.v.npcDriver = false;
}

void removeAll() {
	for (int i = 0; i < MAX; i++) remove(i);
}

// CVehicle::ProcessBuoyancy. Water contact is independent of cabin sealing.
bool waterContact(const Vehicle& v) {
	float level;
	if (world::area() || !v.inArea(0) || !water::levelAt(v.pos[0],v.pos[1],level)) return false;
	float low=v.pos[2];
	if (vehmdl::ready(v.model)) {
		const auto* m=vehmdl::get(v.model);
		const float axis[]={v.right[2],v.fwd[2],v.up[2]};
		for (int i=0;i<3;++i) low+=axis[i]*(axis[i]<0 ? m->bmax[i] : m->bmin[i]);
	}
	return low+.05f<level;
}

bool cabinSubmerged(const Vehicle& v) {
	float level;
	if (world::area() || !v.inArea(0) || (v.rules.flags & scm::EntityRules::Watertight)) return false;
	float head[]={0,0,.8f},point[3];
	if (vehmdl::ready(v.model)) {
		const auto* m=vehmdl::get(v.model);
		head[1]=m->seat[1];
		head[2]=m->seat[2]+.75f;
	}
	toWorld(v,head,point);
	return water::levelAt(point[0],point[1],level) && point[2]<level;
}

void setControls(int id, const Controls& ctl) {
	if (!get(id) || g_cars[id].v.frozen) return;
	g_cars[id].pad = g_cars[id].v.scriptDisabled ? Controls{0,0,0,0,0,true,false} : ctl;
}

void ejectDriver(int id, bool byPlayer) {
	Vehicle* v = get(id);
	if (!v || !v->npcDriver) return;
	const bool cop = v->policePursuit || isPatrolCar(v->modelId);
	if (!v->bikeImpact && !v->inWater) scm_host::driverDisplaced(id);
	v->npcDriver = v->policePursuit = false;
	g_cars[id].pad = {};
	const Model* m = vehmdl::get(v->model);
	if (m) {
		peds::carjackEject(*v, m->info.modelFlags & 4, cop, byPlayer);
	}
	if (byPlayer) player::registerCrime(cop ? player::Crime::AssaultCop : player::Crime::Assault,-1-id);
}

void holdPosition(int id) {
	Vehicle* v = get(id);
	if (!v) return;
	auto& c = g_cars[id];
	c.move = c.turn = {};
	c.speedFwd = 0;
	v->speedFwd = v->moveSpeed[0] = v->moveSpeed[1] = v->moveSpeed[2] = 0;
	c.pad = {};
}

// 0519 owns the motion lock. Collision streaming and playback pause
// have independent lifetimes, and explicit placement remains available.
void freezePosition(int id, bool frozen) {
	auto* v = get(id);
	if (!v || v->frozen == frozen) return;
	auto& c = g_cars[id];
	v->frozen = frozen;
	holdPosition(id);
	c.fakePhysics = 0;
	v->asleep = false;
	if (!frozen) return;
	c.gas = c.brake = 0;
	v->gas = v->brake = v->skid = 0;
	for (int i = 0; i < NUM_WHEELS; ++i) {
		c.wheelSpin[i] = c.slip[i] = 0;
		c.wheelPlaneValid[i] = 0;
	}
}

void releaseLink(int id,const float* impulse,bool spin) {
	auto* v=get(id);
	if (!v || !v->linked) return;
	v->linked=false;
	if (v->frozen) { holdPosition(id); return; }
	v->asleep=false;
	auto& c=g_cars[id];
	c.fakePhysics=0;
	for (int k=0; k<3; ++k) v->moveSpeed[k]+=clampf(impulse[k]*.02f,-5.f,5.f);
	v->speedFwd=dot(v->moveSpeed,v->fwd);
	c.speedFwd=fx::fromFloat(v->speedFwd);
	c.turn={};
	if (spin) {
		// Apply the release impulse off-centre in the vehicle frame.
		const float lateral=dot(v->right,impulse),along=dot(v->fwd,impulse);
		const float yaw=clampf((along-lateral)*.008f,-.18f,.18f);
		c.turn=fx::fromFloat3(v->up)*fx::fromFloat(yaw);
	}
	pull(c);
}

void playbackPose(int id, const float* pos, const float* right, const float* forward, const float* velocity) {
	auto* v = get(id);
	if (!v) return;
	auto& c = g_cars[id];
	float delta[3];
	for (int k = 0; k < 3; ++k) {
		delta[k] = pos[k] - v->pos[k];
		v->pos[k] = pos[k];
		v->moveSpeed[k] = velocity[k];
		v->right[k] = right[k];
		v->fwd[k] = forward[k];
	}
	normalise(v->fwd);
	cross(v->right, v->fwd, v->up);
	normalise(v->up);
	cross(v->fwd, v->up, v->right);
	advanceCutsceneWheels(id, dot(delta, v->fwd));
	v->speedFwd = dot(v->moveSpeed, v->fwd);
	c.speedFwd = fx::fromFloat(v->speedFwd);
	c.turn = {};
	pull(c);
}

float handlingMass(int id) {
	return get(id) ? g_cars[id].h.mass : 0.f;
}

void syncScriptPose(int id) {
	if (!get(id)) return;
	Car& c=g_cars[id];
	pull(c);
	c.speedFwd=fx::dot(c.move,c.fwd);
	c.v.speedFwd=fx::toFloat(c.speedFwd);
	c.fakePhysics=0;
	c.v.asleep=false;
}

static void clearContacts(Car& c) {
	contacts::recent.forget(contacts::car(int(&c-g_cars)));
	auto* v = &c.v;
	v->numContact = 0;
	v->bodySupported=false;
	c.numContact = c.driveOnGround = 0;
	c.impactJ = c.immersion = 0;
	v->inWater = false;
	v->skid = 0;
	for (int i=0;i<NUM_WHEELS;++i) {
		c.wheelPlaneValid[i] = 0;
		c.wheelCounts[i] = c.slip[i] = 0;
		c.skidMark[i] = -1;
		c.susp[i] = c.frac[i] = fx::ONE;
		v->susp[i] = 1.f;
	}
}

// CPlane::SetPlaneStartInAir. Keep position and heading, discard runway
// contacts and residual spin including motion inherited from a teleport.
void startAirborne(int id) {
	auto* v=get(id);
	if (!v || v->cls!=CLS_PLANE || v->held() || v->status==STATUS_WRECKED ||
	    v->mods.engineBroken || v->linked || v->playback) return;
	auto& c=g_cars[id];
	clearContacts(c);
	c.turn={}; c.pad={};
	v->handbrake=false;
	v->exactPlacement=true;
	v->gearUp=true;
	v->gearTravel=Vehicle::gearTicks;
	v->scriptThrottle=1;
	const float h=heading(*v);
	const float right[]={cosf(h),sinf(h),0},forward[]={-right[1],right[0],0};
	const float speed=fmaxf(.5f,v->speedFwd);
	const float move[]={forward[0]*speed,forward[1]*speed,0};
	playbackPose(id,v->pos,right,forward,move);
	fullRotor(id);
}

void setArea(int id, int area) {
	auto* v = get(id);
	if (!v || !world::validArea(area) || v->area == area) return;
	v->area = area;
	clearContacts(g_cars[id]);
	v->collisionLoad.tick(false);
	if (v->collisionLoad.mode == scm::CollisionLoad::Request) loadCollision(id,true);
}

// CAutomobile::Teleport. Keep orientation and motion, discard contact information
// from the old location before importing the new origin into fixed point.
void teleportExact(int id, float x, float y, float z) {
	auto* v = get(id);
	if (!v) return;
	auto& c = g_cars[id];
	v->pos[0]=x; v->pos[1]=y; v->pos[2]=z;
	v->exactPlacement = !c.placed;
	clearContacts(c);
	syncScriptPose(id);
	if (v->collisionLoad.mode == scm::CollisionLoad::Request) {
		v->collisionLoad = {};
		loadCollision(id,true);
	}
	if (player::driving() && player::vehicleId()==id) player::syncTripSeat();
}

void syncOrientation(int id) {
	auto* v=get(id);
	if (!v) return;
	auto& c=g_cars[id];
	syncScriptPose(id);
	c.numContact=c.driveOnGround=v->numContact=0;
	v->bodySupported=false;
	for (int i=0;i<NUM_WHEELS;++i) {
		c.wheelPlaneValid[i]=0;
		c.wheelCounts[i]=0;
		c.susp[i]=c.frac[i]=fx::ONE;
		v->susp[i]=1.f;
	}
	if (player::driving() && player::vehicleId()==id) player::syncTripSeat();
}

bool airborne(int id) {
	const auto* v=get(id);
	if (!v || v->cls==CLS_TRAIN || v->inWater || v->linked || !vehmdl::ready(v->model)) return false;
	if (!v->scriptFlight && (v->numContact || v->bodySupported || v->asleep)) return false;
	if (!col::available()) return false;
	// Project the oriented box onto world Z for roof, side and nose landings.
	const auto* m=vehmdl::get(v->model);
	const float axis[]={v->right[2],v->fwd[2],v->up[2]};
	float low=v->pos[2]-.45f;
	for (int j=0;j<3;++j) low+=axis[j]*(axis[j]<0 ? m->bmax[j] : m->bmin[j]);
	col::Hit hit{};
	return !col::groundAt(v->pos[0],v->pos[1],v->pos[2],low,hit);
}

void setTurnSpeed(int id, const float* world, bool add) {
	const auto* v=get(id);
	if (!v || v->held() || v->linked || v->playback || v->cls==CLS_TRAIN) return;
	for (int i=0;i<3;++i) if (!isfinite(world[i])) return;
	Car& c=g_cars[id];
	// Bound angular steps before converting to fixed point.
	for (int i=0;i<3;++i) {
		const float base=add ? fx::toFloat(c.turn[i]) : 0.f;
		c.turn[i]=fx::fromFloat(clampf(base+world[i]*.02f,-.5f,.5f));
	}
	c.fakePhysics=0;
	c.v.asleep=false;
}

void setForwardSpeed(int id, float speed) {
	auto* v = get(id);
	if (!v || v->frozen || v->status == STATUS_WRECKED || !isfinite(speed)) return;
	Car& c = g_cars[id];
	// SCM uses metres per second. Physics stores movement per 50 Hz step.
	v->speedFwd = clampf(speed * .02f, -5.f, 5.f);
	for (int k = 0; k < 3; ++k) v->moveSpeed[k] = v->fwd[k] * v->speedFwd;
	c.speedFwd = fx::fromFloat(v->speedFwd);
	c.move = fx::fromFloat3(v->moveSpeed);
	v->asleep = false;
	c.fakePhysics = 0;
}

void setAITraction(int id, float factor) {
	if (get(id) && isfinite(factor))
		g_cars[id].aiTraction = fx::fromFloat(clampf(factor, 0.f, 8.f));
}

void setRouteSeed(int id, int seed) {
	if (!get(id)) return;
	Car& c = g_cars[id];
	c.routeRandom.seed(seed);
	c.route.hasNext=false;
	c.roadNext = -1;
}

// The DS model stores carcols pairs, without PC remap textures.
void setPaint(int id, int paint) {
	auto* v = get(id);
	if (!v) return;
	if (paint==-1 || paint==3) {
		v->paintApplied=false;
		v->paintIndex=0;
	} else if (paint>=0 && paint<scm::paintCount(v->modelId)) {
		v->paintApplied=true;
		v->paintIndex=uint8_t(paint);
	}
}

void scriptDrive(int id, float x, float y, float speed, scm::DriveMode mode) {
	Vehicle* v = get(id);
	if (!v || !v->scriptOwned || v->npcDriver || v->status != STATUS_PHYSICS) return;
	Car& c = g_cars[id];
	v->scriptDriver = true;
	v->engineOn = !v->mods.engineBroken;
	v->asleep = false;
	c.fakePhysics = 0;
	c.driveMode = mode;
	c.goalX = x;
	c.goalY = y;
	c.goalSpeed = scm::cruiseSpeed(speed);
}

bool scriptMoving(int id) {
	const Vehicle* v = get(id);
	return v && v->scriptDriver && g_cars[id].goalSpeed > 0.f;
}

bool roadTraffic(int id) {
	const auto* v = get(id);
	if (!v || !v->npcDriver || v->hidden || !v->scriptAlpha) return false;
	const Car& c = g_cars[id];
	return c.placed && !c.roadblock && c.roadTo >= 0 && vehmdl::ready(v->model);
}

// Ambient drivers use the in-car column of R_Norm. Keep lane following,
// obstacle braking and mission speed orders in charge of the actual drive.
void alertTraffic(float x,float y) {
	for (int i=0;i<MAX;++i) {
		if (!roadTraffic(i)) continue;
		auto& c=g_cars[i];
		const auto& v=c.v;
		if (!v.inArea(world::area()) || v.scriptOwned || v.scriptDriver || v.policePursuit ||
		    v.playerOwned || v.cruiseSet || c.escapeTicks || v.status==STATUS_WRECKED) continue;
		const float dx=x-v.pos[0],dy=y-v.pos[1];
		if (dx*dx+dy*dy>18.f*18.f) continue;
		const int task=scm_host::vm().pedEventTask(65538,scm::Reaction::Normal,15,1,true,rand());
		if (task==726) c.escapeTicks=120;
	}
}

bool onScreen(int id) {
	const auto* v = get(id);
	return v && v->inArea(world::area()) && !v->hidden && g_cars[id].placed && vehmdl::ready(v->model) &&
	       peds::visible(v->pos[0], v->pos[1], v->pos[2], fx::toFloat(g_cars[id].radius));
}

void switchSiren(int id, bool on) {
	auto* v = get(id);
	if (!v || v->status == STATUS_WRECKED) return;
	auto& ticks = g_cars[id].alarmTicks;
	g_cars[id].muteSiren=!on;
	v->siren = on && scm::TrafficRules::emergencyModel(v->modelId);
	if (!on) ticks = 0;
	else if (!v->siren && !ticks) ticks = v->status == STATUS_PLAYER ? 15 * 60 : -1;
}

void setDriver(int id, bool isPlayer, bool scripted) {
	Vehicle* v = get(id);
	if (!v || v->status == STATUS_WRECKED) return;
	if (isPlayer && v->npcDriver) ejectDriver(id); // direct entry
	v->temporary={};
	g_cars[id].pieceTicks=0;
	g_cars[id].responseTicks=0;
	g_cars[id].yieldSide=0;
	v->scriptDisabled=false;
	v->scriptDriver = false;
	v->status = isPlayer ? STATUS_PLAYER : STATUS_PHYSICS;
	v->npcDriver = v->policePursuit = false;
	if (isPlayer && !scripted && v->generatedUnowned && !v->playerOwned)
		player::registerCrime(player::Crime::Theft,-1-id);
	if (isPlayer && g_cars[id].alarmTicks < 0) g_cars[id].alarmTicks = 15 * 60;
	if (isPlayer) g_cars[id].ambientTrain = false;
	if (isPlayer) v->playerOwned = true;
	if (isPlayer && !v->engineOn && !v->mods.engineBroken) {
		v->engineOn = v->type != vehdata::VEH_BMX;   // CAEVehicleAudioEntity::JustGotInVehicleAsDriver -> AE_START_ENGINE
		if (v->engineOn) aeveh::event(v->audio, aeveh::EV_START_ENGINE, v->pos[0], v->pos[1], v->pos[2]);
		if (v->type == vehdata::VEH_BMX) v->engineOn = true;   // pedals: "engine" = the rider
	}
	Car& c = g_cars[id];
	c.pad = {};
	if (!isPlayer) {
		c.pad.handbrake = true;
		v->engineOn = false;
	}
	v->asleep = false;
	c.fakePhysics = 0;
}

// distance (xy) from a point to the body box, and the door point for cars
int findEnterable(float x, float y, float z, float range) {
	int best = -1;
	float bd = range * range;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.inArea(world::area()) || v.hidden || v.status == STATUS_WRECKED || !c.placed || v.up[2] < 0.5f) continue;
		if (v.ignoreEntry || !v.access.canEnter(true) || !vehdata::enterable(v.vehIndex)) continue;
		if (v.scriptOwned && scm_host::driverProtected(i)) continue;
		const Model* m = vehmdl::get(v.model);
		if (!m) continue;
		const float p[3] = { x, y, z };
		float l[3];
		toLocal(v, p, l);
		if (fabsf(l[2] - m->seat[2]) > 4.0f) continue;
		float d;
		if (v.cls == CLS_AUTOMOBILE && !isRemote(v.modelId)) {
			const float dl[3] = { m->bmin[0] - 0.4f, m->seat[1], 0.0f };
			float w[3];
			toWorld(v, dl, w);
			d = (w[0] - x) * (w[0] - x) + (w[1] - y) * (w[1] - y);
		} else {
			const float dx = l[0] < m->bmin[0] ? m->bmin[0] - l[0] : l[0] > m->bmax[0] ? l[0] - m->bmax[0] : 0.0f;
			const float dy = l[1] < m->bmin[1] ? m->bmin[1] - l[1] : l[1] > m->bmax[1] ? l[1] - m->bmax[1] : 0.0f;
			d = (dx + 1.0f) * (dx + 1.0f) + dy * dy;
		}
		if (d < bd) { bd = d; best = i; }
	}
	return best;
}

void setDoor(int id, int door, float ratio) {
	Vehicle* v = get(id);
	if (!v || (unsigned)door >= NUM_DOORS || v->dmg[COMP_DOOR_LF + door] == DMG_MISSING) return;
	Car& c = g_cars[id];
	ratio = clampf(ratio, 0.0f, 1.0f);
	if (!ratio) v->freeDoors&=~(1u<<door);
	const float old = v->door[door];
	v->door[door] = ratio;
	const uint32_t bit = 1u << door;
	if (ratio > 0.05f && !(c.doorSound & bit)) {
		c.doorSound |= bit;
		aeveh::event(v->audio, aeveh::EV_DOOR_OPEN, v->pos[0], v->pos[1], v->pos[2]);
	}
	if (ratio < 0.02f && old >= 0.02f && (c.doorSound & bit)) {
		c.doorSound &= ~bit;
		aeveh::event(v->audio, aeveh::EV_DOOR_CLOSE, v->pos[0], v->pos[1], v->pos[2]);
	}
}

// ---- damage (CAutomobile::VehicleDamage + CDamageManager, reduced) ----------------
static bool detachable(int comp) { return comp >= COMP_DOOR_LF && comp <= COMP_BUMP_REAR; }

static void spawnDebris(Car& c, int comp) {
	Model* m = vehmdl::get(c.v.model);
	if (!m) return;
	for (int i = 0; i < m->numParts; i++) {
		const Part& p = m->parts[i];
		if (p.comp != comp || (p.variant == VAR_OK && (c.hasDam & (1u << comp)))) continue;   // the damaged mesh flies off (or the only one)
		for (Debris& d : s_debris) {
			if (d.used) continue;
			d = {};
			d.used = true;
			d.model = c.v.model;
			d.part = (uint8_t)i;
			memcpy(d.pos, c.v.pos, sizeof d.pos);
			memcpy(d.r, c.v.right, 12);
			memcpy(d.r + 3, c.v.fwd, 12);
			memcpy(d.r + 6, c.v.up, 12);
			for (int k = 0; k < 3; k++) d.vel[k] = c.v.moveSpeed[k] * 50.0f;
			float side[3];
			const float l[3] = { m->hinge[comp][0], m->hinge[comp][1], m->hinge[comp][2] };
			dirToWorld(c.v, l, side);
			normalise(side);
			madd(d.vel, side, frand(2.0f, 4.0f));
			d.vel[2] += frand(2.0f, 5.0f);
			d.w[0] = frand(-6.0f, 6.0f); d.w[1] = frand(-6.0f, 6.0f); d.w[2] = frand(-3.0f, 3.0f);
			d.life = 8.0f;
			break;
		}
		if (p.variant == VAR_DAM || !(c.hasDam & (1u << comp))) break;
	}
}

static void damageComp(Car& c, int comp, float amount, bool melee=false) {
	Vehicle& v = c.v;
	if (v.rules.flags & scm::EntityRules::HideDamage) return;
	if (comp <= COMP_WHEEL || comp >= COMP_COUNT || v.dmg[comp] == DMG_MISSING) return;
	v.compDamage[comp] += amount;
	if (v.compDamage[comp] > 150.0f && v.dmg[comp] == DMG_OK) {
		v.dmg[comp] = DMG_DAMAGED;
		if (comp == COMP_WINDSCREEN && !c.windscreenSaid) {
			c.windscreenSaid = true;
			aeveh::event(v.audio, aeveh::EV_WINDSCREEN, v.pos[0], v.pos[1], v.pos[2]);
		}
	}
	if (!melee && detachable(comp) && v.compDamage[comp] > 2500.0f && v.dmg[comp] == DMG_DAMAGED) {
		changePart(int(&c-g_cars),comp,DMG_MISSING,true);
	}
}

static int sideDoor(const Vehicle& v,const Model& m,const float local[3]) {
	if (!v.access.canDamageDoors()) return -1;
	const bool rear=m.hinge[COMP_DOOR_LR][1]!=0.f || m.hinge[COMP_DOOR_LR][0]!=0.f;
	const bool front=!rear || local[1]>m.seat[1]-.5f;
	return local[0]<0.f ? (front ? COMP_DOOR_LF : COMP_DOOR_LR) : (front ? COMP_DOOR_RF : COMP_DOOR_RR);
}

void vehicleDamage(Car& c, int source) {
	Vehicle& v = c.v;
	const float di = c.damageIntensity;
	c.damageIntensity = 0.0f;
	if (v.status == STATUS_WRECKED) return;
	const float minDmg = vehicle_damage::threshold(c.h.mass);
	// Signal only severe impacts. The host checks each rider's SCM policy.
	if (v.cls==CLS_BIKE && di>minDmg*5.f && di>35.f) v.bikeImpact=true;
	if (di <= minDmg) return;
	const bool driven = source >= 0 && player::driving() && player::vehicleId() == source;
	if (!scm_host::rules().allowsCar(v.rules, scm::EntityRules::Collision, driven)) return;
	if (v.health > 0.f && c.h.collisionDamageMult > 0.f)
		scm_host::carDamaged(int(&c - g_cars), source, driven, source >= 0 ? scm::Rammed : scm::UnknownDamage);
	aeveh::event(v.audio, aeveh::EV_CRASH, c.impactPos[0], c.impactPos[1], c.impactPos[2], di);
	const auto* other=get(source);
	const bool occupied=player::driving() && player::vehicleId()==int(&c-g_cars);
	const float loss=vehicle_damage::healthLoss(di,c.h.mass,c.h.collisionDamageMult,occupied,driven,
	        v.rules.flags&scm::EntityRules::Strong,v.modelId,other ? other->modelId : 0);
	if (v.health>0 && loss>=v.health && other && other->modelId==432 && !occupied) {
		blowUp(int(&c-g_cars));
		return;
	}
	if (loss>0 && v.health>0) v.health=fmaxf(1.f,v.health-loss);
	const Model* m = vehmdl::get(v.model);
	if (!m) return;
	float l[3];
	toLocal(v, c.impactPos, l);
	using vehicle_damage::Part;
	const float panel=component(di,Part::Panel);
	if (l[1] > m->bmax[1] * 0.6f) {
		damageComp(c, COMP_BUMP_FRONT, panel);
		if (v.dmg[COMP_BUMP_FRONT] != DMG_OK && di > c.h.mass * .2f) {
			damageComp(c, COMP_BONNET, component(di,Part::Hood));
			damageComp(c, COMP_WINDSCREEN, component(di,Part::Glass));
		}
	} else if (l[1] < m->bmin[1] * 0.6f) {
		damageComp(c, COMP_BUMP_REAR, panel);
		if (v.dmg[COMP_BUMP_REAR] != DMG_OK) damageComp(c, COMP_BOOT, panel);
	} else if (l[2] > m->bmax[2] * 0.6f) {
		damageComp(c, COMP_WINDSCREEN, component(di,Part::Glass));
	} else damageComp(c,sideDoor(v,*m,l),component(di,Part::Door));
}

static void startFx(const float p[3]) {
	Fx* f = &s_fx[0];
	for (Fx& x : s_fx)
		if (!x.used) { f = &x; break; }
	*f = { true, { p[0], p[1], p[2] }, 0.0f };
}

// CAutomobile::BlowUpCar
static void wreck(int id, bool scene, bool effect, bool sound) {
	Vehicle* vp = get(id);
	if (!vp || vp->status == STATUS_WRECKED) return;
	Car& c = g_cars[id];
	Vehicle& v = *vp;
	const bool driven = player::vehicleId() == id;
	v.status = STATUS_WRECKED;
	if (!scene && v.playerCausePlusOne) {
		player::registerCrime(wanted_rules::wreck(v.modelId,v.cls==CLS_HELI || v.cls==CLS_PLANE),-1-id);
		scm_host::vm().frenzyEvent(v.modelId,v.playerCausePlusOne-1,true,v.cls==CLS_BIKE);
	}
	v.temporary={};
	v.scriptDriver = v.npcDriver = false;
	v.health = 0.0f;
	v.engineOn = false;
	v.asleep = false;
	c.fakePhysics = 0;
	c.wreckedMs = 0;
	c.wreckBurn = effect ? 20000.0f : 0.f;
	if (!v.frozen) {
		c.move.z += fx::F(0.13);
		c.turn.x += fx::fromFloat(frand(-0.04f, 0.04f));
		c.turn.y += fx::fromFloat(frand(-0.04f, 0.04f));
	}
	if (!(v.rules.flags & scm::EntityRules::HideDamage)) {
		for (int comp : { COMP_BONNET, COMP_BOOT, COMP_DOOR_LF, COMP_DOOR_RF, COMP_DOOR_LR, COMP_DOOR_RR })
			if (v.dmg[comp] != DMG_MISSING && (comp == COMP_BONNET || rand() % 3 == 0)) {
				if (v.dmg[comp] == DMG_OK) v.dmg[comp] = DMG_DAMAGED;
				if (effect) spawnDebris(c, comp);
				v.dmg[comp] = DMG_MISSING;
			}
		if (c.hasDam & (1u << COMP_WINDSCREEN)) v.dmg[COMP_WINDSCREEN] = DMG_DAMAGED;
	}
	if (effect) startFx(v.pos);
	if (sound) aeveh::event(v.audio, aeveh::EV_EXPLOSION, v.pos[0], v.pos[1], v.pos[2]);
	if (scene) return; // BlowUpCarCutSceneNoExtras never propagates blast damage.
	scm_host::vm().effects.recordExplosion(v.pos[0],v.pos[1],v.pos[2],3,scm_host::host().objectArea());
	// CExplosion::AddExplosion (EXPLOSION_CAR): the player inside or near takes it
	const float dx = player::g.x - v.pos[0], dy = player::g.y - v.pos[1], dz = player::g.z - v.pos[2];
	const float d = sqrtf(dx * dx + dy * dy + dz * dz);
	if (driven) player::vehicleExploded(id);
	else if (d < 7.0f) player::explosionDamage(v.pos[0], v.pos[1], v.pos[2], (1.0f - d / 7.0f) * 80.0f, id);
	auto& host = scm_host::host();
	col::blastProps(v.pos[0], v.pos[1], v.pos[2], 7.f, 120.f);
	host.objects.blast(v.pos[0], v.pos[1], v.pos[2], 7.f, 120.f, host.objectArea(), false);
	peds::explosion(v.pos[0], v.pos[1], v.pos[2], 7.0f, 120.0f, false, false, id);
	// wake every vehicle in the blast
	for (Car& o : g_cars) {
		if (o.v.status == STATUS_FREE || &o == &c) continue;
		const float ex = o.v.pos[0] - v.pos[0], ey = o.v.pos[1] - v.pos[1];
		const float e = sqrtf(ex * ex + ey * ey);
		if (e < 8.0f) {
			if (!o.v.frozen) {
				o.v.asleep = false;
				o.fakePhysics = 0;
				o.move.x += fx::fromFloat(ex / (e + 0.5f) * 0.05f);
				o.move.y += fx::fromFloat(ey / (e + 0.5f) * 0.05f);
				o.move.z += fx::F(0.06);
			}
			if (scm_host::rules().allowsCar(o.v.rules, scm::EntityRules::Explosion)) {
				if (o.v.health > 0.f) scm_host::carDamaged(int(&o - g_cars), id, false, scm::Blast);
				o.v.health -= (1.0f - e / 8.0f) * 500.0f;
			}
		}
	}
	hud::log("veh #%d blew up", id);
}

void blowUp(int id) { wreck(id, false, true, true); }
void blowUpCutscene(int id, bool effect, bool sound) { wreck(id, true, effect, sound); }

// CDamageManager component changes leave health and neighbouring parts intact.
void changePart(int id, int comp, CompState state, bool debris) {
	Vehicle* v = get(id);
	if (!v || comp < COMP_DOOR_LF || comp >= COMP_COUNT) return;
	if (state!=DMG_OK && (v->rules.flags & scm::EntityRules::HideDamage)) return;
	Car& c = g_cars[id];
	if (state == DMG_DAMAGED) {
		if (v->dmg[comp] == DMG_OK) damageComp(c, comp, 151.f);
		return;
	}
	if (state == DMG_MISSING) {
		if (v->dmg[comp] == DMG_MISSING) return;
		if (debris && vehmdl::ready(v->model)) spawnDebris(c, comp);
		aeveh::event(v->audio, aeveh::EV_PART_OFF, v->pos[0], v->pos[1], v->pos[2]);
	}
	v->dmg[comp] = state;
	v->compDamage[comp] = 0;
	if (comp == COMP_WINDSCREEN) c.windscreenSaid = false;
	static_assert(COMP_BOOT - COMP_DOOR_LF + 1 == NUM_DOORS);
	if (comp <= COMP_BOOT) {
		const int door = comp - COMP_DOOR_LF;
		v->door[door] = 0;
		v->freeDoors&=~(1u<<door);
		c.doorSound &= ~(1u << door);
	}
}

// CDamageManager::SetDoorStatus. Swinging is independent of entry locks.
void controlDoor(int id,int door,int state,float ratio) {
	auto* v=get(id);
	if (!v || unsigned(door)>=NUM_DOORS || unsigned(state)>4 || !isfinite(ratio)) return;
	const int comp=COMP_DOOR_LF+door;
	if (state==4) { changePart(id,comp,DMG_MISSING,false); return; }
	if (v->dmg[comp]==DMG_MISSING || (state<2 && v->dmg[comp]!=DMG_OK))
		changePart(id,comp,DMG_OK,false);
	if (state>=2) changePart(id,comp,DMG_DAMAGED,false);
	setDoor(id,door,ratio);
	const unsigned bit=1u<<door;
	v->freeDoors=(v->freeDoors & ~bit) | ((state&1) ? bit : 0);
}

bool onFire(int id) {
	const auto* v=get(id);
	return v && (v->status==STATUS_WRECKED ? g_cars[id].wreckBurn>0.f :
		scm_host::rules().carBurning(v->rules,v->health,v->playerCausePlusOne!=0));
}

void repair(int id) {
	Vehicle* v = get(id);
	if (!v) return;
	v->health = 1000.0f;
	v->playerCausePlusOne=0;
	v->burnTimer = 0.0f;
	v->burst = 0;
	memset(v->door, 0, sizeof v->door);
	v->freeDoors=0;
	g_cars[id].doorSound = 0;
	memset(v->dmg, 0, sizeof v->dmg);
	memset(v->compDamage, 0, sizeof v->compDamage);
	if (v->status == STATUS_WRECKED) v->status = player::vehicleId() == id ? STATUS_PLAYER : STATUS_PHYSICS;
	v->mods.engineBroken=false;
	if (v->status == STATUS_PLAYER) v->engineOn = true;
	g_cars[id].windscreenSaid = false;
	g_cars[id].wreckBurn = 0.0f;
}

void flip(int id) {
	Vehicle* v = get(id);
	if (!v) return;
	v->up[0] = 0.0f; v->up[1] = 0.0f; v->up[2] = 1.0f;
	v->fwd[2] = 0.0f;
	if (len(v->fwd) < 0.1f) { v->fwd[0] = 0.0f; v->fwd[1] = 1.0f; }
	normalise(v->fwd);
	cross(v->fwd, v->up, v->right);
	v->pos[2] += 1.5f;
	memset(v->moveSpeed, 0, 12);
	Car& c = g_cars[id];
	pull(c);
	c.turn = { 0, 0, 0 };
	v->asleep = false;
	c.fakePhysics = 0;
}

void setHealth(int id, float h) {
	if (Vehicle* v=get(id)) {
		v->health=h;
		if (h>=250.f) { v->playerCausePlusOne=0; v->burnTimer=0; }
	}
}

// CAutomobile::BurstTyre
void burstTyre(int id, int wheel) {
	if (scm_host::rules().carsCanBeDamaged && wheel >= -1 && wheel < NUM_WHEELS)
		setTyresBurst(id, wheel < 0 ? 0x0F : 1u << wheel, true);
}

void setTyresBurst(int id, uint8_t bits, bool burst) {
	Vehicle* v = get(id);
	if (!v || v->cls == CLS_BOAT || v->cls == CLS_TRAIN) return;
	bits &= 0x0F;
	if (!burst) {
		v->burst &= ~bits;
		return;
	}
	if (!vehicle_action::puncture(v->burst,bits,v->rules.flags & scm::EntityRules::ProtectTyres)) return;
	v->asleep = false;
	g_cars[id].fakePhysics = 0;
	aeveh::event(v->audio, aeveh::EV_TYRE_BURST, v->pos[0], v->pos[1], v->pos[2]);
}

void explosion(float x, float y, float z, float radius, float damage,bool byPlayer) {
	const float r2 = radius * radius;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || v.status == STATUS_WRECKED || !c.placed || !v.inArea(world::area())) continue;
		const float dx = v.pos[0] - x, dy = v.pos[1] - y, dz = v.pos[2] - z;
		const float d2 = dx * dx + dy * dy + dz * dz;
		if (d2 >= r2) continue;
		const float d = sqrtf(d2);
		const float falloff = 1.0f - d / radius;
		v.asleep = false;
		const bool allowed = scm_host::rules().allowsCar(v.rules, scm::EntityRules::Explosion, byPlayer);
		if (allowed && damage > 0.f && v.health > 0.f) scm_host::carDamaged(i, -1, byPlayer, scm::Blast);
		if (allowed) v.health -= damage * falloff * 5.0f;
		if (!v.frozen) {
			const float inv = d > 0.2f ? 1.0f / d : 0.0f;
			const float k = falloff * 0.28f;
			c.move.x += fx::fromFloat(dx * inv * k);
			c.move.y += fx::fromFloat(dy * inv * k);
			c.move.z += fx::fromFloat(k * 0.7f);
		}
		if (allowed && v.health <= 0.0f) blowUp(i);
	}
}

// CWeapon::DoBulletImpact on a vehicle: the wheels first (spheres at the
// wheel centres), then the body box
bool bulletHit(const float a[3], const float b[3], float damage, int type) {
	const auto kind = scm::EntityRules::proofFor(type);
	const bool bullet = kind == scm::EntityRules::Bullet;
	float bestT = 1.0f;
	int bestCar = -1, bestWheel = -1;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !c.placed || v.noCollision || !v.inArea(world::area()) || player::vehicleId() == i) continue;
		const Model* m = vehmdl::get(v.model);
		if (!m) continue;
		float la[3], lb[3];
		toLocal(v, a, la);
		toLocal(v, b, lb);
		const float d[3] = { lb[0] - la[0], lb[1] - la[1], lb[2] - la[2] };
		// slab test against the body box (+ the wheels)
		float t0 = 0.0f, t1 = bestT;
		bool miss = false;
		for (int k = 0; k < 3 && !miss; k++) {
			const float lo = m->bmin[k] - (k == 2 ? 0.5f : 0.1f), hi = m->bmax[k] + 0.1f;
			if (fabsf(d[k]) < 1e-6f) { miss = la[k] < lo || la[k] > hi; continue; }
			float ta = (lo - la[k]) / d[k], tb = (hi - la[k]) / d[k];
			if (ta > tb) { const float s = ta; ta = tb; tb = s; }
			if (ta > t0) t0 = ta;
			if (tb < t1) t1 = tb;
			miss = t0 > t1;
		}
		if (miss) continue;
		int wheel = -1;
		if (bullet && v.cls != CLS_BOAT && v.cls != CLS_TRAIN)
			for (int w = 0; w < 4; w++) {
				const float r = m->wheelRadius[w == WHEEL_FL || w == WHEEL_FR ? 0 : 1] + 0.08f;
				const float* wc = m->wheelPos[w];
				float best = 1e9f, tw = 0.0f;
				for (int s = 0; s <= 8; s++) {   // closest approach (a few samples are plenty)
					const float t = t0 + (t1 - t0) * (float)s / 8.0f;
					const float e[3] = { la[0] + d[0] * t - wc[0], la[1] + d[1] * t - wc[1], la[2] + d[2] * t - (wc[2] + m->wheelPos[w][2] * 0.0f) };
					const float dd = dot(e, e);
					if (dd < best) { best = dd; tw = t; }
				}
				if (best < r * r && tw <= t0 + (t1 - t0) && (wheel < 0 || tw < t0)) { wheel = w; t0 = tw; }
			}
		if (t0 < bestT) { bestT = t0; bestCar = i; bestWheel = wheel; }
	}
	if (bestCar < 0) return false;
	Vehicle& v = g_cars[bestCar].v;
	if (v.status==STATUS_WRECKED || v.health<=0.f || !(damage>0.f) ||
	    !scm_host::rules().allowsCar(v.rules,kind,true)) return true;
	if (bestWheel >= 0) burstTyre(bestCar, bestWheel);
	scm_host::carDamaged(bestCar,-1,true,type);
	if (kind==scm::EntityRules::Melee) {
		float hit[3];
		for (int k=0;k<3;++k) hit[k]=a[k]+(b[k]-a[k])*bestT;
		aeveh::event(v.audio,aeveh::EV_BODY_HIT,hit[0],hit[1],hit[2]);
		if (v.cls==CLS_AUTOMOBILE && !(v.rules.flags & scm::EntityRules::HideDamage)) {
			const Model& m=*vehmdl::get(v.model);
			float local[3];
			toLocal(v,hit,local);
			const int part=local[1]>m.bmax[1]*.6f ? int(COMP_BUMP_FRONT) :
			               local[1]<m.bmin[1]*.6f ? int(COMP_BUMP_REAR) : sideDoor(v,m,local);
			// Use the model's damaged variant after repeated strikes. A
			// hand strike never detaches a panel or punctures a tyre.
			damageComp(g_cars[bestCar],part,fminf(damage*8.f,100.f),true);
		}
	}
	// DS models lack a tank node. Limit the script override to a body hit
	// on a damaged vehicle and respect both damage proof flags.
	if (bullet && bestWheel<0 && damage>0 && v.health<250.f && (v.rules.flags & scm::EntityRules::PetrolWeakpoint) &&
	    scm_host::rules().allowsCar(v.rules,scm::EntityRules::Explosion,true)) {
		blowUp(bestCar);
		return true;
	}
	v.health=fmaxf(0.f,v.health-damage*.5f);
	v.asleep = false;
	g_cars[bestCar].fakePhysics = 0;
	return true;
}

// ---- simulation ---------------------------------------------------------------------
bool inRange(const Vehicle& v) {
	const float playerXY[] = {player::g.x, player::g.y};
	return agentWithin(v.pos, playerXY, ACTIVE_RANGE);
}

static float roadX(const peddata::PathNode* n) { return n->x * 0.125f; }
static float roadY(const peddata::PathNode* n) { return n->y * 0.125f; }
static bool roadOpen(const peddata::PathNode* n) {
	return n && !(n->flags & (peddata::ROAD_SWITCHED_OFF | peddata::ROAD_BLOCK | peddata::ROAD_WATER));
}

template<bool Spawn = false, typename F>
static void openRoads(float x, float y, float radius, F fn) {
	using peddata::PathFilter;
	peddata::visitOpenNodes<!Spawn>(x, y, radius, Spawn ? PathFilter::RoadSpawn : PathFilter::Road, fn);
}

struct RoadCandidate { float d2; int index; };
static_assert(sizeof(RoadCandidate) == 8 && offsetof(RoadCandidate, index) == 4);
static_assert(offsetof(peddata::PathNode, x) == 0 && offsetof(peddata::PathNode, y) == 2 &&
              offsetof(peddata::PathNode, z) == 4);

// CPathFind::FindNodeClosestToCoors. Search resident cells without paging.
static int nearbyRoads(const float* pos,float radius,RoadCandidate* nearest,int limit) {
	if (limit<=0) return 0;
	int count=0;
	openRoads(pos[0],pos[1],radius,[&](int i, const auto* n) {
		float xyz[3];
		routePosition(n, xyz);
		const float dx=xyz[0]-pos[0], dy=xyz[1]-pos[1], dz=xyz[2]-pos[2];
		const float d2=dx*dx+dy*dy+dz*dz;
		if (d2>radius*radius || (count==limit && d2>=nearest[count-1].d2)) return true;
		int at=count<limit ? count++ : count-1;
		routeInsert(nearest, at, d2, i);
		return true;
	});
	return count;
}

bool closestRoad(float x,float y,float z,int rank,float* out) {
	if (rank<1 || rank>16 || fabsf(x)>4096 || fabsf(y)>4096) return false;
	const float pos[]={x,y,z};
	RoadCandidate nearest[16];
	if (nearbyRoads(pos,160.f,nearest,rank)<rank) return false;
	const auto* a=peddata::roadNode(nearest[rank-1].index);
	out[0]=roadX(a); out[1]=roadY(a); out[2]=peddata::nodeZ(a);
	out[3]=0;
	for (int k=0;k<a->numLinks;++k) {
		const auto* b=peddata::roadNode(peddata::roadLink(a,k));
		if (!roadOpen(b)) continue;
		const float dx=roadX(b)-out[0], dy=roadY(b)-out[1];
		if (dx==0 && dy==0) continue;
		out[3]=atan2f(-dx,dy)*57.29577951f;
		if (out[3]<0) out[3]+=360;
		break;
	}
	return true;
}

// CPathFind::FindNextNodeWandering / FindClosestStraightRoad. Only
// resident road links are safe to inspect during a script tick.
bool straightRoad(float x,float y,float z,float lo,float hi,float* out) {
	if (world::area() || lo>160.f) return false;
	hi=fminf(hi,160.f);
	float best=hi*hi+1.f;
	bool found=false;
	openRoads(x,y,hi,[&](int, const auto* a) {
		const float ax=roadX(a)-x,ay=roadY(a)-y,az=peddata::nodeZ(a)-z;
		const float d=ax*ax+ay*ay+az*az;
		if (d<lo*lo || d>hi*hi || d>=best) return true;
		for (int k=0;k<a->numLinks;++k) {
			const auto* b=peddata::roadNode(peddata::roadLink(a,k));
			if (!roadOpen(b)) continue;
			const float bx=roadX(b)-x,by=roadY(b)-y,bz=peddata::nodeZ(b)-z;
			const float d2=bx*bx+by*by+bz*bz;
			const float dx=bx-ax,dy=by-ay,dz=bz-az,len=dx*dx+dy*dy;
			if (d2<lo*lo || d2>hi*hi || len<1.f || dz*dz>len*.25f) continue;
			best=d;
			out[0]=roadX(a); out[1]=roadY(a); out[2]=peddata::nodeZ(a);
			out[3]=roadX(b); out[4]=roadY(b); out[5]=peddata::nodeZ(b);
			found=true;
			break;
		}
		return true;
	});
	if (found) {
		out[6]=atan2f(out[0]-out[3],out[4]-out[1])*57.29577951f;
		if (out[6]<0) out[6]+=360.f;
	}
	return found;
}

// Reuse the existing suspension and wheel reset for trip skips and road recovery.
void placeOnRoad(int id,float x,float y,float z,float fx,float fy) {
	auto* v=get(id);
	if (!v) return;
	Car& c=g_cars[id];
	const float r[] = {fy, -fx, 0}, f[] = {fx, fy, 0}, up[] = {0, 0, 1};
	holdPosition(id);
	positionCutscene(id, x, y, z + .75f, r, f, up);
	c.numContact = 0;
	for (int w = 0; w < NUM_WHEELS; ++w) {
		c.susp[w] = c.frac[w] = fx::ONE;
		c.wheelCounts[w] = c.wheelSpin[w] = c.slip[w] = 0;
	}
	c.impactJ = c.lean = 0;
	c.damageIntensity = 0;
	c.fakePhysics = 0;
	v->asleep = false;
	c.roadFrom = c.roadNext = -1;
	c.roadTo = -1;
	physPlace(c);
	publish(c);
}

static bool allowedLink(const Vehicle& v,const peddata::PathNode* a,const peddata::PathNode* b);

// Only back out of a genuine stalled drive, never a scripted stop.
void tryUnstick(int id) {
	auto* v=get(id);
	if (!v || !scriptMoving(id) || v->status!=STATUS_PHYSICS || v->cls!=CLS_AUTOMOBILE ||
	    !g_cars[id].placed || v->linked || v->held() || v->playback || v->temporary.ticks ||
	    (v->cruiseSet && !v->cruiseLimit) || fabsf(v->speedFwd)>.01f || v->up[2]<.7f ||
	    !inRange(*v) || !col::available() || player::vehicleId()==id) return;
	auto behind=[&](float x,float y,float z) {
		x-=v->pos[0]; y-=v->pos[1];
		const float d=x*v->fwd[0]+y*v->fwd[1];
		return d<0 && d>-8.f && fabsf(x*v->right[0]+y*v->right[1])<3.5f && fabsf(z-v->pos[2])<3.f;
	};
	if (behind(player::g.x,player::g.y,player::g.z)) return;
	for (int i=0;i<MAX;++i) {
		const auto* o=get(i);
		if (o && o!=v && o->inArea(world::area()) && !o->noCollision && behind(o->pos[0],o->pos[1],o->pos[2])) return;
	}
	for (int side=-1;side<=1;++side) {
		const float a[]={v->pos[0]+side*v->right[0],v->pos[1]+side*v->right[1],v->pos[2]+.3f};
		const float b[]={a[0]-5*v->fwd[0],a[1]-5*v->fwd[1],a[2]};
		col::Hit hit{};
		if (col::castSegment(a,b,hit)) return;
	}
	const auto& c=g_cars[id];
	const float lateral=(c.goalX-v->pos[0])*v->right[0]+(c.goalY-v->pos[1])*v->right[1];
	v->temporary.set(lateral<0 ? 14 : 13,550);
}

// CStuckCarCheck::WarpVehicle. Consider only resident roads and keep the
// search bounded even when a mission supplies a large node count.
bool recoverOnRoad(int id, int nodes) {
	Vehicle* v = get(id);
	if (!v || world::area() || v->held() || v->playback || v->status == STATUS_WRECKED ||
	    (v->cls != CLS_AUTOMOBILE && v->cls != CLS_BIKE)) return false;
	Car& c = g_cars[id];
	if (!c.placed || c.cutscene || v->linked || !v->inArea(world::area())) return false;
	RoadCandidate nearest[8];
	const int count=nearbyRoads(v->pos,60.f,nearest,nodes>8 ? 8 : nodes);
	for (int i = 0; i < count; ++i) {
		const auto* a = peddata::roadNode(nearest[i].index);
		if (!roadOpen(a) || (v->avoidTransitions && zones::cityAt(v->pos[0],v->pos[1],v->pos[2])!=
		    zones::cityAt(roadX(a),roadY(a),peddata::nodeZ(a)))) continue;
		float best = -2.f, fx = 0, fy = 0;
		for (int k = 0; k < a->numLinks; ++k) {
			const auto* b = peddata::roadNode(peddata::roadLink(a, k));
			if (!allowedLink(*v,a,b)) continue;
			const float dx = roadX(b) - roadX(a), dy = roadY(b) - roadY(a);
			const float len = sqrtf(dx*dx + dy*dy);
			if (len < 1.f || fabsf(peddata::nodeZ(b) - peddata::nodeZ(a)) > .5f * len) continue;
			const float dot = (dx*v->fwd[0] + dy*v->fwd[1]) / len;
			if (dot > best) { best = dot; fx = dx/len; fy = dy/len; }
		}
		if (best < -1.5f) continue;
		const float x = roadX(a) + fy*1.35f, y = roadY(a) - fx*1.35f, z = peddata::nodeZ(a);
		float level;
		if (water::levelAt(x, y, level) && level > z) continue;
		const float px = x - player::g.x, py = y - player::g.y;
		if (player::vehicleId() != id && px*px + py*py < 16.f) continue;
		bool clear = true;
		for (const auto& other : g_cars) {
			if (&other == &c || other.v.status == STATUS_FREE) continue;
			const float dx = x - other.v.pos[0], dy = y - other.v.pos[1];
			if (dx*dx + dy*dy < 49.f) { clear = false; break; }
		}
		if (!clear) continue;
		// Check walls where the nearby collision list is available.
		for (int end = -1; end <= 1; ++end) {
			float sx = x + end * 1.7f * fx, sy = y + end * 1.7f * fy;
			if (col::pushSphere(sx, sy, z + 1.f, .8f)) { clear = false; break; }
		}
		if (!clear) continue;
		placeOnRoad(id,x,y,z,fx,fy);
		v->temporary={};
		c.route={};
		c.roadTo = nearest[i].index;
		return true;
	}
	return false;
}

// Never clone an ambulance into ordinary traffic after its call ends.
static bool randomTrafficModel(int model) { return model!=416 && model!=407; }

static int trafficModel(const peddata::Zone* zone) {
	const int forced=scm_host::rules().traffic.forcedModel;
	if (forced>=0) return vehdata::findModel(forced);
	if (!zone) return -1;
	peddata::PopRow row;
	const int wd = player::g_weekday, hour = (int)player::g_clockH;
	const int weekend = wd == 7 || wd == 0 ? 1 : wd == 1 ? hour < 20 : wd == 6 ? hour >= 20 : 0;
	if (!peddata::popRow(zone->popType, weekend, hour / 2, row) || !row.maxCars) return -1;
	int gangSum = 0;
	for (int g = 0; g < 10; g++) gangSum += zone->gang[g];
	const int gangWeight = (int)fminf(50.0f, (float)gangSum * 0.5f) * row.percGang / 100;
	const int dealerWeight = zone->dealer * row.percDealers / 100;
	for (int attempt = 0; attempt < 12; attempt++) {
		int group = -1;
		const int category = rand() % 100;
		if (category < gangWeight && gangSum) {
			int pick = rand() % gangSum;
			for (int g = 0; g < 10; g++) {
				if (pick < zone->gang[g]) { group = 18 + g; break; }
				pick -= zone->gang[g];
			}
		} else if (category < gangWeight + dealerWeight) group = 28;
		if (group < 0) {
			int total = 0;
			for (int g = 0; g < peddata::NUM_PERC_GROUPS; g++) total += row.group[g];
			if (!total) return -1;
			int pick = rand() % total;
			for (int g = 0; g < peddata::NUM_PERC_GROUPS; g++) {
				if (pick < row.group[g]) { group = g; break; }
				pick -= row.group[g];
			}
		}
		const int n = peddata::carGroupSize(group);
		if (!n) continue;
		const int index = peddata::carGroupMember(group, rand() % n);
		if (index<0 || !randomTrafficModel(vehdata::modelId(index))) continue;
		if (vehdata::type(index) == vehdata::VEH_CAR || vehdata::type(index) == vehdata::VEH_MTRUCK) return index;
	}
	return -1;
}

int spawnGenerated(const scm::CarGenerator& g) {
	const int index = g.modelId == -1 ? trafficModel(peddata::zoneAt(g.x, g.y)) : vehdata::findModel(g.modelId);
	if (index < 0 || scm_host::rules().traffic.blocked(vehdata::modelId(index))) return -1;
	for (const auto& c : g_cars) {
		if (c.v.status == STATUS_FREE || fabsf(c.v.pos[2] - g.z) > 3.f) continue;
		const float dx = c.v.pos[0] - g.x, dy = c.v.pos[1] - g.y;
		if (dx * dx + dy * dy < 3.f * 3.f) return -1;
	}
	const int id = spawn(index, g.x, g.y, g.z + 0.5f, g.heading * (3.14159265f / 180.f));
	if (id < 0) return -1;
	auto& c = g_cars[id];
	c.v.generatedUnowned = !g.owned;
	if ((unsigned)g.prim < 256) c.v.colPrim = g.prim;
	if ((unsigned)g.sec < 256) c.v.colSec = g.sec;
	if (g.lockChance && rand() % 100 < g.lockChance) c.v.access.lock = scm::CarAccess::Locked;
	if (g.alarmChance && rand() % 100 < g.alarmChance) c.alarmTicks = -1;
	return id;
}

void avoidTransitions(int id,bool enabled) {
	if (auto* v=get(id)) {
		v->avoidTransitions=enabled;
		g_cars[id].roadNext=-1;
	}
}

static bool allowedLink(const Vehicle& v,const peddata::PathNode* a,const peddata::PathNode* b) {
	if (!roadOpen(b)) return false;
	if (!v.avoidTransitions) return true;
	if (!a) return false;
	const int city=zones::cityAt(v.pos[0],v.pos[1],v.pos[2]);
	return city==zones::cityAt(roadX(a),roadY(a),peddata::nodeZ(a)) &&
	       city==zones::cityAt(roadX(b),roadY(b),peddata::nodeZ(b));
}

static int chooseRoad(Car& c, int from, int at) {
	const peddata::PathNode* n = peddata::roadNode(at);
	if (!roadOpen(n)) return -1;
	int pick = -1, choices = 0;
	for (int k = 0; k < n->numLinks; k++) {
		const int b = peddata::roadLink(n, k);
		const peddata::PathNode* to = peddata::roadNode(b);
		if (b==from || !allowedLink(c.v,n,to)) continue;
		if (!routeLink(n, to, 8 * 8)) continue;
		// A forced turn must not consume a seeded route choice.
		++choices;
		if (choices==1 || !(c.routeRandom.seeded ? c.routeRandom.next() % unsigned(choices) : unsigned(rand()) % unsigned(choices)))
			pick=b;
	}
	return pick >= 0 ? pick : allowedLink(c.v,n,peddata::roadNode(from)) ? from : -1;
}

// CCarCtrl::JoinCarWithRoadSystem. Reuse traffic links without giving
// population management ownership of a mission car or its driver.
bool approachRoad(int id, float destX, float destY, float& x, float& y, float cutoff) {
	const auto* v = get(id);
	if (!v) return false;
	const float dx = destX-v->pos[0], dy = destY-v->pos[1];
	const float d2 = dx*dx+dy*dy;
	if (d2 <= cutoff*cutoff) return false;
	// Pick a loaded forward link only at waypoint boundaries. A dead end
	// falls back to direct steering instead of repeatedly visiting a node.
	float best = d2;
	bool found = false;
	openRoads(v->pos[0],v->pos[1],36.f,[&](int, const auto* a) {
		if (fabsf(peddata::nodeZ(a)-v->pos[2]) > 6.f) return true;
		const float ax=roadX(a)-v->pos[0], ay=roadY(a)-v->pos[1];
		if (ax*ax+ay*ay > 18.f*18.f) return true;
		for (int k=0; k<a->numLinks; ++k) {
			const auto* b = peddata::roadNode(peddata::roadLink(a,k));
			if (!allowedLink(*v,a,b) || fabsf(peddata::nodeZ(b)-v->pos[2]) > 8.f) continue;
			const float bx=roadX(b)-v->pos[0], by=roadY(b)-v->pos[1];
			if (bx*bx+by*by < 16.f || (bx-ax)*dx+(by-ay)*dy <= 0) continue;
			const float score=(dx-bx)*(dx-bx)+(dy-by)*(dy-by)+ax*ax+ay*ay;
			if (score >= best) continue;
			TrafficRoute route{};
			if (!route.segment(*a,*b)) continue;
			x=roadX(b)+route.laneX*v->lane.scale();
			y=roadY(b)+route.laneY*v->lane.scale();
			found=true; best=score;
		}
		return true;
	});
	return found;
}

bool wanderLinkOpen(int id) {
	if (!get(id)) return false;
	const auto& c=g_cars[id];
	const auto* a=peddata::roadNode(c.roadFrom);
	return roadOpen(a) && allowedLink(c.v,a,peddata::roadNode(c.roadTo));
}

bool wanderTarget(int id, bool first, float& x, float& y) {
	const Vehicle* v = get(id);
	if (!v) return false;
	auto& c = g_cars[id];
	int from = c.roadTo, to = first ? -1 : chooseRoad(c, c.roadFrom, from);
	if (to < 0) {
		// A nearby node can be a dead end or have no loaded neighbours.
		// Score complete segments and prefer targets ahead of the bonnet.
		float best = 1e10f;
		openRoads(v->pos[0], v->pos[1], 72.f, [&](int i, const auto* a) {
			if (fabsf(peddata::nodeZ(a) - v->pos[2]) > 10.f) return true;
			const float ax = roadX(a) - v->pos[0], ay = roadY(a) - v->pos[1];
			const float d2 = ax*ax + ay*ay;
			if (d2 > 72.f * 72.f || d2 >= best) return true;
			for (int k = 0; k < a->numLinks; ++k) {
				const int j = peddata::roadLink(a, k);
				const auto* b = peddata::roadNode(j);
				if (!allowedLink(*v,a,b)) continue;
				const float bx = roadX(b) - v->pos[0], by = roadY(b) - v->pos[1];
				if (!routeLink(a, b, 8 * 8) || bx*bx + by*by < 9.f) continue;
				const float along = bx*v->fwd[0] + by*v->fwd[1];
				const float side = bx*v->right[0] + by*v->right[1];
				const float score = d2 + side*side + (along < 0.f ? 2500.f : 0.f);
				if (score < best) { best = score; from = i; to = j; }
			}
			return true;
		});
	}
	if (to < 0) return false;
	const auto* a = peddata::roadNode(from);
	const auto* b = peddata::roadNode(to);
	if (!a || !b || !c.route.segment(*a, *b)) return false;
	c.roadFrom = from;
	c.roadTo = to;
	const float shift = v->lane.scale() - 1.f;
	x = c.route.targetX + shift*c.route.laneX;
	y = c.route.targetY + shift*c.route.laneY;
	return true;
}

static void nextRoad(Car& c) {
	const auto* here=peddata::roadNode(c.roadTo);
	const int pick = allowedLink(c.v,here,peddata::roadNode(c.roadNext)) ? c.roadNext : chooseRoad(c, c.roadFrom, c.roadTo);
	if (pick < 0) {
		// Paging out the next road does not vacate the driver's seat.
		c.pad = {};
		c.pad.handbrake = true;
		return;
	}
	c.committed=false;
	c.passTarget=c.passScan=c.blockedTicks=c.queue.ticks=0;
	c.roadFrom = c.roadTo;
	c.roadTo = (int16_t)pick;
	c.roadNext = -1;
}

// The script query and CCarCtrl must agree about the closest obstacle.
static int laneObstacle(const Vehicle& v,float& gap,float& side,bool& opposing,int skip=-1) {
	int best=-1;
	for (int i=0;i<MAX;++i) {
		const auto* other=get(i);
		if (i==skip || !other || other==&v || !g_cars[i].placed || other->hidden || other->noCollision ||
		    !world::shareArea(v.area,other->area)) continue;
		const auto* m=vehmdl::get(other->model);
		const float length=m ? fmaxf(m->bmax[1],-m->bmin[1]) : 0.f;
		if (length<=2.75f && !trafficLaneCandidate(v.pos,v.fwd,v.right,other->pos)) continue;
		bool oncoming;
		if (!scm::inLane(v.pos,v.fwd,v.right,other->pos,other->fwd,gap,side,oncoming,length)) continue;
		best=i;
		opposing=oncoming;
	}
	return best;
}

int blockingCar(int id) {
	const auto* v=get(id);
	if (!v || v->hidden || !v->inArea(world::area()) || !g_cars[id].placed) return -1;
	float gap=12.f,side=0;
	bool opposing=false;
	return laneObstacle(*v,gap,side,opposing);
}

// Test both edges of the lane change against resident collision.
static bool passingPoint(int id,int obstacle,float& x,float& y,bool moving) {
	const auto* v=get(id);
	const auto* b=get(obstacle);
	if (!v || !b || (!moving && fabsf(b->speedFwd)>.015f) || !inRange(*v) || !col::available()) return false;
	const float dx=b->pos[0]-v->pos[0], dy=b->pos[1]-v->pos[1];
	const float along=dx*v->fwd[0]+dy*v->fwd[1];
	if (along<4.f) return false;
	const float side=dx*v->right[0]+dy*v->right[1];
	float shift=side>0 ? -4.f : 4.f;
	for (int attempt=0;attempt<2;++attempt,shift=-shift) {
		if (fabsf(shift-side)<3.5f) continue;
		const float tx=b->pos[0]+(shift-side)*v->right[0]-2.f*v->fwd[0];
		const float ty=b->pos[1]+(shift-side)*v->right[1]-2.f*v->fwd[1];
		bool clear=true;
		for (int i=0;i<MAX && clear;++i) {
			const auto* o=get(i);
			if (!o || o==v || o==b || o->hidden || o->noCollision || !world::shareArea(v->area,o->area)) continue;
			const float ox=o->pos[0]-tx,oy=o->pos[1]-ty;
			if (fabsf(ox*v->right[0]+oy*v->right[1])<3.f &&
			    fabsf(ox*v->fwd[0]+oy*v->fwd[1])<10.f && fabsf(o->pos[2]-v->pos[2])<3.f) clear=false;
		}
		for (int edge=-1;edge<=1 && clear;edge+=2) {
			const float a[]={v->pos[0]+edge*v->right[0],v->pos[1]+edge*v->right[1],v->pos[2]+.4f};
			const float end[]={tx+edge*v->right[0],ty+edge*v->right[1],a[2]};
			col::Hit hit{};
			clear=!col::castSegment(a,end,hit);
		}
		if (clear) { x=tx; y=ty; return true; }
	}
	return false;
}

bool passingPoint(int id,int obstacle,float& x,float& y) {
	return passingPoint(id,obstacle,x,y,false);
}

static bool pursuing(const Vehicle& v) {
	const auto& r=scm_host::rules();
	return v.policePursuit && r.traffic.emergency && r.pursuit(player::g.wantedLevel) &&
	       (v.modelId!=523 || r.copsOnBikes);
}

static bool sounding(const Car& c) {
	const auto& v=c.v;
	return !c.muteSiren && (v.siren || pursuing(v)) && !v.hidden && v.status!=STATUS_WRECKED;
}

// CCarCtrl::MakeWayForCarWithSiren. Only move out of a closing unit's
// corridor. Keep ordinary following distance and check the shoulder.
static int yieldSide(const Car& c) {
	const auto& v=c.v;
	if (!v.npcDriver || v.scriptOwned || v.playerOwned || v.policePursuit || v.siren ||
	    v.status!=STATUS_PHYSICS || !c.placed || !v.inArea(0)) return 0;
	for (const auto& unit:g_cars) {
		const auto& u=unit.v;
		if (!unit.placed || u.status==STATUS_FREE || !u.inArea(0) || !sounding(unit) ||
		    u.speedFwd<.025f || fabsf(u.pos[2]-v.pos[2])>2.5f) continue;
		const float dx=v.pos[0]-u.pos[0],dy=v.pos[1]-u.pos[1];
		const float ahead=dx*u.fwd[0]+dy*u.fwd[1];
		if (ahead<0 || ahead>18.f || fabsf(dx*u.right[0]+dy*u.right[1])>3.f) continue;
		if (fabsf(v.fwd[0]*u.fwd[0]+v.fwd[1]*u.fwd[1])<.65f) continue;
		const int side=dx*v.right[0]+dy*v.right[1]<-.5f ? -1 : 1;
		for (const auto& other:g_cars) {
			const auto& o=other.v;
			if (&other==&c || o.status==STATUS_FREE || !o.inArea(0) || !other.placed ||
			    fabsf(o.pos[2]-v.pos[2])>2.5f) continue;
			const float x=o.pos[0]-v.pos[0],y=o.pos[1]-v.pos[1];
			const float across=side*(x*v.right[0]+y*v.right[1]);
			if (across>.4f && across<4.f && fabsf(x*v.fwd[0]+y*v.fwd[1])<5.f) return 2;
		}
		if (inRange(v) && col::available()) {
			const float end[]={v.pos[0]+side*2.5f*v.right[0]+3.f*v.fwd[0],
			                   v.pos[1]+side*2.5f*v.right[1]+3.f*v.fwd[1],v.pos[2]};
			col::Hit hit{};
			if (col::castSegment(v.pos,end,hit) || peds::inDrivingLane(v)) return 2;
		}
		return side;
	}
	return 0;
}

static world::RoadLight s_signals[24];
static int s_signalCount;
static_assert(sizeof(world::RoadLight)==8);

// CCarCtrl: a committed car clears the junction even if the light changes.
// At unsignalled crossings, a stable slot order breaks simultaneous arrivals.
static float junctionLimit(Car& c,const peddata::PathNode& node,float distance2,uint32_t ticks) {
	if (c.committed || node.numLinks<3 || distance2>256.f) return 1.f;
	const auto& v=c.v;
	const bool east=abs(c.route.bx-c.route.ax)>abs(c.route.by-c.route.ay);
	const auto& p=player::g;
	const bool signal=!scm_host::rules().vehicleBlackout && !riotTraffic(scm_host::rules().riots,p.x,p.y,p.z) &&
	                  trafficSignalNear(s_signals,s_signalCount,&node);
	if (signal && stopForLight(trafficPhase(ticks,east)))
		return approachSpeed(distance2);
	if (distance2>121.f) return 1.f;
	for (const auto& o:g_cars) {
		const auto& u=o.v;
		if (&o==&c || !o.placed || u.status==STATUS_FREE || u.hidden || u.noCollision ||
		    !u.inArea(0) || fabsf(u.pos[2]-v.pos[2])>3.f) continue;
		const float x=u.pos[0]-roadX(&node),y=u.pos[1]-roadY(&node);
		const float d=x*x+y*y;
		if (d>121.f) continue;
		if (crossingPriority(d,u.fwd[0]*v.fwd[0]+u.fwd[1]*v.fwd[1],x*u.fwd[0]+y*u.fwd[1],
		                     o.committed,!signal && o.roadTo==c.roadTo && u.npcDriver && &o<&c,
		                     u.status==STATUS_PLAYER && u.speedFwd>.04f))
			return approachSpeed(distance2);
	}
	if (distance2<64.f) c.committed=true;
	return 1.f;
}

// Stay offset until the rear clears the obstacle. Recheck the parallel
// lane for approaching cars throughout the manoeuvre.
static bool bypass(Car& c,float& tx,float& ty,float d2) {
	auto& v=c.v;
	if (c.yieldSide || c.escapeTicks || v.scriptOwned || v.siren || d2<81.f) {
		c.passTarget=c.passScan=0;
		return false;
	}
	if (!c.passTarget) {
		if (d2<=900.f || v.convoy || v.mods.engineBroken || v.speedFwd<-.01f ||
		    (v.cruiseSet && v.cruiseLimit<.07f)) return false;
		const bool stopped=v.speedFwd<=.015f;
		if (stopped ? (c.queue.ticks<90 || (c.queue.ticks<255 ? c.queue.ticks%30 : (++c.passScan % 30))) :
		    (v.drivingStyle==0 || v.drivingStyle==6 || d2<=2025.f || ((++c.passScan)&7))) return false;
		float gap=15.f,side=0,px,py;
		bool opposing=false;
		const int id=laneObstacle(v,gap,side,opposing);
		const auto* b=get(id);
		if (!b || g_cars[id].junctionWait || b->siren || b->policePursuit || b->convoy) return false;
		const bool moving=slowPass(v.drivingStyle,gap,d2,b->speedFwd,opposing);
		if (moving) {
			if (v.fwd[0]*b->fwd[0]+v.fwd[1]*b->fwd[1]<.9f) return false;
		} else if (!passWindow(gap,d2,b->speedFwd,opposing) ||
		           (b->npcDriver && !b->mods.engineBroken && b->status!=STATUS_WRECKED &&
		            g_cars[id].queue.ticks<180)) return false;
		if (peds::inDrivingLane(v) || !passingPoint(int(&c-g_cars),id,px,py,moving)) return false;
		c.passSide=(px-v.pos[0])*v.right[0]+(py-v.pos[1])*v.right[1]>0 ? 1 : -1;
		c.passTarget=id+1;
		c.passScan=0;
	}
	const auto* b=get(c.passTarget-1);
	const float rx=c.route.laneX/1.35f,ry=c.route.laneY/1.35f;
	const float ahead=b ? (b->pos[1]-v.pos[1])*rx-(b->pos[0]-v.pos[0])*ry : -10.f;
	if (!b || ahead< -6.f || ahead>16.f || fabsf(b->pos[2]-v.pos[2])>3.f || b->speedFwd<-.02f || (ahead>7.f && b->speedFwd>.075f)) {
		c.passTarget=0;
		return false;
	}
	const float shift=4.f*c.passSide;
	const float side=tx*rx+ty*ry+shift;
	for (const auto& other:g_cars) {
		const auto& o=other.v;
		if (&other==&c || &o==b || !other.placed || o.status==STATUS_FREE || o.hidden ||
		    o.noCollision || !o.inArea(0) || fabsf(o.pos[2]-v.pos[2])>3.f) continue;
		const float x=o.pos[0]-v.pos[0],y=o.pos[1]-v.pos[1],along=y*rx-x*ry;
		if (along> -7.f && along<30.f && fabsf(x*rx+y*ry-side)<2.8f) {
			c.passTarget=0;
			return false;
		}
	}
	const float look=clampf(ahead-2.f,3.f,6.f);
	tx=side*rx-look*ry;
	ty=side*ry+look*rx;
	return true;
}

static void steerTo(Car& c, bool physics, float tx, float ty, float corner, float limitSpeed=1.f, int skip=-1) {
	Vehicle& v = c.v;
	const float cross = v.fwd[0] * ty - v.fwd[1] * tx;
	const float along = v.fwd[0] * tx + v.fwd[1] * ty;
	const float angle = trig::atan2(-cross, along);
	v.handbrake = false;
	v.engineOn = !v.mods.engineBroken;
	v.asleep = false;
	c.pad = { trafficSteer(angle * (v.improvedHandling ? 1.6f : 1.2f), 0.7f), 0.35f, 0.0f, 0.0f, 0.0f, false, false };
	float gap = 100.0f, obstacleSide = 0.f;
	const Vehicle* leader=nullptr;
	const int mode = v.drivingStyle;
	bool opposing=false;
	const int obstacleId=laneObstacle(v,gap,obstacleSide,opposing,skip);
	const auto* obstacle=get(obstacleId);
	if (obstacle && v.convoy && obstacle->convoy && !opposing) leader=obstacle;
	const float dist = sqrtf(tx * tx + ty * ty);
	// CCarCtrl driving modes. Ambient signal limits are applied after cruise overrides.
	if (mode == 3 && !leader) gap = 100.f;
	if (mode == 6 && peds::inDrivingLane(v)) gap = 0;
	const bool avoid = !leader && (c.responseTicks || mode == 2 || mode == 5 || mode == 6);
	const bool passing=skip>=0 || (v.scriptDriver && c.driveMode==scm::DriveMode::Passing);
	// CAutomobile squares steering input. Use the full lock while
	// leaving the lane so the nose clears the stopped vehicle in time.
	if (passing) c.pad.steer=trafficSteer(angle*2.5f,1.f);
	const float stop = leader ? 6.f : (passing || mode==1) ? 4.f : avoid ? 3.f : 7.f;
	if (!passing && avoid && (v.scriptDriver || c.responseTicks || v.lane.against) && gap < 12.f && gap > stop) {
		// 073B grants permission to pass. Never mirror the whole route.
		float side=obstacleSide>0 ? -1.f : 1.f;
		if (v.lane.against && !opposing) {
			bool clear=true;
			for (const auto& o:g_cars) {
				if (&o==&c || &o.v==obstacle || !o.placed || o.v.status==STATUS_FREE || o.v.hidden ||
				    o.v.noCollision || !world::shareArea(v.area,o.v.area) || fabsf(o.v.pos[2]-v.pos[2])>3.f) continue;
				const float x=o.v.pos[0]-v.pos[0],y=o.v.pos[1]-v.pos[1];
				const float ahead=x*v.fwd[0]+y*v.fwd[1],across=x*v.right[0]+y*v.right[1];
				if (ahead>-6.f && ahead<32.f && across<-.5f && across>-6.f) { clear=false; break; }
			}
			if (clear && obstacleSide>-.5f) side=v.lane.scale(true);
			else if (!clear && side<0) side=0;
		} else if (side<0) side=0;
		const float correction=side*(12.f-gap)*.055f;
		c.pad.steer = trafficSteer(c.pad.steer + correction, .8f);
	}
	float cruise = v.mods.engineBroken ? 0.f : (v.scriptDriver || c.pieceTicks || c.responseTicks || (v.modelId==523 && pursuing(v))) ? c.goalSpeed : c.escapeTicks ? .135f : streetSpeed(mode);
	if (v.cruiseSet && !v.mods.engineBroken)
		cruise=v.scriptDriver ? fminf(cruise,v.cruiseLimit) : v.cruiseLimit;
	if (c.yieldSide && !v.scriptDriver) {
		cruise=fminf(cruise,.035f);
		if (c.yieldSide!=2) c.pad.steer=trafficSteer(c.pad.steer+.43f*c.yieldSide,.65f);
	}
	cruise=fminf(cruise,limitSpeed);
	if (!v.mods.engineBroken && obstacle && gap<30.f && (!passing || skip>=0)) {
		const float projected=opposing ? 0.f : obstacle->moveSpeed[0]*v.fwd[0]+obstacle->moveSpeed[1]*v.fwd[1];
		const float spacing=!v.scriptDriver && !avoid && !leader ? stop+fmaxf(0.f,v.speedFwd)*18.f : stop;
		cruise=scm::followingSpeed(cruise,gap,spacing,v.speedFwd,projected,mode,leader!=nullptr);
	}
	float turnSpeed;
	if (v.scriptDriver) {
		const bool race=c.driveMode==scm::DriveMode::Racing;
		const float approach=dist*(race ? .035f : .017f);
		turnSpeed=fminf(approach,cruise/(1.f+fabsf(angle)*(race ? .55f : 1.f)));
	} else turnSpeed=dist<14.f ? cruise*(1.f-.61f*fminf(corner,1.f)) : cruise;
	const float targetSpeed = trafficTarget(gap, stop, turnSpeed, cruise);
	if (v.npcDriver) c.queue.step(!passing && !leader && !opposing && obstacle && !g_cars[obstacleId].junctionWait && gap<12.f &&
	                            !v.scriptOwned && !v.siren && !c.responseTicks && !c.yieldSide &&
	                            limitSpeed>=1.f && !v.mods.engineBroken && (!v.cruiseSet || v.cruiseLimit>0) &&
	                            fabsf(v.speedFwd)<.015f && fabsf(obstacle->speedFwd)<.015f);
	// Ease off as the car reaches cruise. A fixed throttle and a wide
	// braking dead band otherwise overshoot low speed orders repeatedly.
	if (physics && (v.scriptDriver || v.npcDriver || v.cruiseSet || limitSpeed<1.f))
		c.pad.accel=clampf((targetSpeed-v.speedFwd)*22.f,0.f,.35f);
	const float tolerance=v.cruiseSet ? .002f : .01f;
	if (!cruise || trafficBrake(gap, stop, v.speedFwd, physics ? targetSpeed+tolerance : FLT_MAX)) {
		c.pad.accel = 0.0f;
		if ((v.scriptDriver || !cruise) && v.speedFwd <= 0.02f) c.pad.handbrake = true;
		else c.pad.brake = gap < 4.0f || !cruise ? 0.8f : 0.2f;
	}
	if (physics) return;
	// Mirror SET_CAR_TRACTION when a car leaves the full tyre simulation.
	const float grip=fx::toFloat(c.aiTraction);
	const float delta=targetSpeed-v.speedFwd;
	const float speed=c.aiTraction==fx::ONE ? trafficAdvance(v.speedFwd,delta,cruise) :
	    trafficSignedAdvance(v.speedFwd,delta,(delta<0 ? .005f : .003f)*grip);
	const float limit=(v.improvedHandling ? .035f : .025f)*fminf(grip,2.f);
	const float turn = trafficSteer(avoid || c.yieldSide ? c.pad.steer : angle, limit);
	const float h = heading(v) - turn;
	const float sn = sinf(h), cs = cosf(h);
	v.fwd[0] = -sn; v.fwd[1] = cs;
	v.right[0] = cs; v.right[1] = sn;
	v.pos[0] += v.fwd[0] * speed * (50.f/60.f);
	v.pos[1] += v.fwd[1] * speed * (50.f/60.f);
	v.moveSpeed[0] = v.fwd[0] * speed;
	v.moveSpeed[1] = v.fwd[1] * speed;
	v.moveSpeed[2] = 0.0f;
	v.speedFwd = speed;
	v.skid = 0.0f;
	pull(c);
}

// CBoat::ProcessControl. No road lanes or traffic lights. Slow down on
// approach and before a turn. Only the nearby hull uses propeller physics.
static void pilotBoat(Car& c,bool physics) {
	auto& v=c.v;
	const float dx=c.goalX-v.pos[0],dy=c.goalY-v.pos[1],distance=sqrtf(dx*dx+dy*dy);
	if (distance<2.f) c.goalSpeed=0;
	const float angle=c.goalSpeed ? trig::atan2(v.fwd[1]*dx-v.fwd[0]*dy,v.fwd[0]*dx+v.fwd[1]*dy) : 0;
	const float cruise=v.mods.engineBroken ? 0 : v.cruiseSet ? v.cruiseLimit : c.goalSpeed;
	float desired=c.goalSpeed ? fminf(cruise,(distance-1.f)*.011f)/(1.f+fabsf(angle)*1.6f) : 0;
	v.asleep=false;
	c.pad={};
	if (physics) {
		c.pad.steer=clampf(angle*1.6f,-1,1);
		c.pad.accel=clampf((desired-v.speedFwd)*12.f,0,1);
		if (v.speedFwd>desired+.01f) c.pad.brake=clampf((v.speedFwd-desired)*5.f,0,.5f);
		return;
	}
	const float h=heading(v)-clampf(angle,-.021f,.021f);
	const float sn=sinf(h),cs=cosf(h);
	float speed=trafficSignedAdvance(v.speedFwd,desired-v.speedFwd,desired<v.speedFwd ? .004f : .002f);
	const float x=v.pos[0]-sn*speed*(50.f/60.f),y=v.pos[1]+cs*speed*(50.f/60.f);
	float level;
	if (water::levelAt(x,y,level)) {
		v.pos[0]=x; v.pos[1]=y;
		v.pos[2]+=clampf(level-v.pos[2],-.025f,.025f);
		v.inWater=true;
	} else speed=0;
	v.right[0]=cs; v.right[1]=sn; v.right[2]=0;
	v.fwd[0]=-sn; v.fwd[1]=cs; v.fwd[2]=0;
	v.up[0]=v.up[1]=0; v.up[2]=1;
	v.moveSpeed[0]=-sn*speed; v.moveSpeed[1]=cs*speed; v.moveSpeed[2]=0;
	v.speedFwd=speed;
	pull(c);
}

// Outside the nearby collision window, temporary actions still have
// to advance the pose. Keep signed velocity so reverse turns work.
static void distantAction(Car& c) {
	auto& v=c.v;
	const bool stop=c.pad.handbrake || v.mods.engineBroken;
	const float limit=v.cruiseSet ? v.cruiseLimit : .2f;
	const float desired=stop ? 0.f : c.pad.brake ? -fminf(.085f,limit) : c.pad.accel*limit;
	const float grip=v.cls==CLS_AUTOMOBILE || v.cls==CLS_BIKE ? fx::toFloat(c.aiTraction) : 1.f;
	const float speed=trafficSignedAdvance(v.speedFwd,desired-v.speedFwd,(stop ? .012f : .005f)*grip);
	const float turn=c.pad.steer*clampf(speed*.32f,-.035f,.035f)*fminf(grip,2.f);
	const float h=heading(v)-turn, sn=sinf(h),cs=cosf(h);
	v.right[0]=cs; v.right[1]=sn;
	v.fwd[0]=-sn; v.fwd[1]=cs;
	v.speedFwd=speed;
	for (int k=0;k<2;++k) {
		v.moveSpeed[k]=v.fwd[k]*speed;
		v.pos[k]+=v.moveSpeed[k]*(50.f/60.f);
	}
	if (v.cls==CLS_PLANE) {
		v.moveSpeed[2]=c.pad.pitch*fabsf(speed)*.3f;
		v.pos[2]+=v.moveSpeed[2]*(50.f/60.f);
	} else v.moveSpeed[2]=0;
	pull(c);
}

static void finishCall(Car& c) {
	c.responseTicks=0;
	c.v.siren=false;
	c.automaticCall=false;
}

static bool deployCrew(Car& c) {
	const auto& v=c.v;
	// Let the medic leave on the side facing the casualty instead of
	// walking straight into the ambulance. Try the other side if blocked.
	const bool medic=v.modelId==416;
	const float side=medic && (c.goalX-v.pos[0])*v.right[0]+(c.goalY-v.pos[1])*v.right[1]<0 ? -2.f : 2.f;
	// Use the nearest end of the cabin when the patient is ahead or behind.
	if (medic) {
		const auto* m=vehmdl::get(v.model);
		const float along=(c.goalX-v.pos[0])*v.fwd[0]+(c.goalY-v.pos[1])*v.fwd[1];
		if (m && (along>m->bmax[1] || along<m->bmin[1])) {
			const float end=along>0 ? m->bmax[1]+.65f : m->bmin[1]-.65f;
			const float x=v.pos[0]+v.fwd[0]*end+v.right[0]*side*.55f;
			const float y=v.pos[1]+v.fwd[1]*end+v.right[1]*side*.55f;
			const float from[]={x,y,v.pos[2]+.5f},to[]={c.goalX,c.goalY,c.goalZ+1.f};
			col::Hit hit{};
			if (!col::castSegment(from,to,hit) && peds::deployResponder(v.modelId,x,y,v.pos[2],c.goalX,c.goalY))
				return true;
		}
	}
	auto deploy=[&](float offset) {
		return peds::deployResponder(v.modelId,v.pos[0]+v.right[0]*offset,
		                             v.pos[1]+v.right[1]*offset,v.pos[2],c.goalX,c.goalY);
	};
	return deploy(side) || (medic && deploy(-side));
}

static bool respond(Car& c,bool physics) {
	auto& v=c.v;
	const auto& rules=scm_host::rules();
	if (--c.responseTicks==0 || v.mods.engineBroken || v.health<250.f ||
	    (c.automaticCall && !rules.traffic.emergency)) { finishCall(c); return false; }
	if (!physics && c.roadPose) {
		const auto* a=peddata::roadNode(c.roadFrom);
		const auto* b=peddata::roadNode(c.roadTo);
		if (roadOpen(a) && roadOpen(b) && c.route.segment(*a,*b)) {
			// On the final leg the destination may be off the road graph.
			// Ease down to the incident's deck until local suspension takes over.
			const float road=c.route.height(*a,*b,v.pos[0],v.pos[1])+TrafficRoute::surfaceOffset;
			const float x=c.goalX-v.pos[0],y=c.goalY-v.pos[1];
			const float blend=clampf((900.f-x*x-y*y)/800.f,0.f,1.f);
			float floor=road+blend*clampf(c.goalZ-road,-3.5f,3.5f);
			col::Hit ground{};
			if (inRange(v) && col::groundAt(v.pos[0],v.pos[1],floor+1.5f,floor-2.f,ground))
				floor=ground.z;
			v.pos[2]+=clampf(floor+c.rideHeight-v.pos[2],-.12f,.12f);
		}
	}
	if (v.modelId==416 && !c.crewDeployed && c.responseTicks%15==0) {
		float pos[3];
		if (peds::patientNear(c.goalX,c.goalY,c.goalZ,7.f,pos)) {
			c.goalX=pos[0]; c.goalY=pos[1]; c.goalZ=pos[2];
		}
	}
	const float dx=c.goalX-v.pos[0],dy=c.goalY-v.pos[1];
	const bool fire=v.modelId==407;
	const float radius=fire ? 11.f : 6.f;
	const bool parkedMedic=!fire && c.crewDeployed;
	if (!parkedMedic && (dx*dx+dy*dy>radius*radius || fabsf(c.goalZ-v.pos[2])>3.5f)) {
		steerTo(c,physics,dx,dy,0,!fire && dx*dx+dy*dy<100.f ? .065f : 1.f);
		return true;
	}
	c.pad={};
	c.pad.handbrake=true;
	if (!physics) {
		v.speedFwd=v.moveSpeed[0]=v.moveSpeed[1]=0.f;
		pull(c);
	}
	if (physics && v.speedFwd>.02f) c.pad.brake=1.f;
	if (parkedMedic || fabsf(v.speedFwd)>.035f) return true;
	if (c.responseTicks>300) c.responseTicks=300;
	if (c.responseTicks%15) return true;
	if (!c.crewDeployed) {
		c.crewDeployed=deployCrew(c);
		// Keep the ambulance parked through the medic's entire task and recovery.
		if (!fire && c.crewDeployed) c.responseTicks=540;
	}
	if (fire) {
		for (auto& target:g_cars) {
			auto& t=target.v;
			if (t.status==STATUS_FREE || &target==&c || !t.inArea(0) || t.scriptOwned ||
			    fabsf(t.pos[2]-v.pos[2])>3.f) continue;
			const float x=t.pos[0]-v.pos[0],y=t.pos[1]-v.pos[1];
			if (x*x+y*y>12.f*12.f) continue;
			col::Hit hit{};
			if (col::castSegment(v.pos,t.pos,hit)) continue;
			if (t.status==STATUS_WRECKED) target.wreckBurn=0;
			else if (rules.carBurning(t.rules,t.health,t.playerCausePlusOne!=0)) {
				t.health=250.f;
				t.burnTimer=0;
			}
		}
	}
	return true;
}

static void driveTraffic(Car& c, bool physics) {
	c.junctionWait=false;
	Vehicle& v = c.v;
	if (c.responseTicks && respond(c,physics)) return;
	if (!pursuing(v)) c.pieceTicks=c.suspectSlowTicks=0;
	else {
		// CSetPiece::Update. Use the scripted approach before handing the
		// patrol back to pursuit. Keep normal lane braking in the approach.
		if (c.pieceTicks) {
			using P=scm::WorldEvents::Piece;
			const float dx=c.goalX-v.pos[0],dy=c.goalY-v.pos[1];
			const float px=player::g.x-v.pos[0],py=player::g.y-v.pos[1];
			const bool block=c.pieceType==P::Block || c.pieceType==P::BlockPair;
			if (dx*dx+dy*dy>9.f && px*px+py*py>36.f) {
				steerTo(c,physics,dx,dy,0);
				--c.pieceTicks;
				return;
			}
			if (block && dx*dx+dy*dy<=9.f && px*px+py*py>36.f) {
				c.pad={};
				c.pad.handbrake=true;
				if (!physics) {
					v.speedFwd=v.moveSpeed[0]=v.moveSpeed[1]=0;
					pull(c);
				}
				if (c.pieceTicks>60) c.pieceTicks=60;
				--c.pieceTicks;
				return;
			}
			c.pieceTicks=0;
		}
		// Police pursuit AI: chase CJ aggressively with siren/lights, deploy foot cop when close
		const float tx = player::g.x - v.pos[0], ty = player::g.y - v.pos[1];
		const float dist = sqrtf(tx * tx + ty * ty);
		const auto* suspect=get(player::vehicleId());
		const float speed=suspect ? 50.f*sqrtf(suspect->moveSpeed[0]*suspect->moveSpeed[0]+suspect->moveSpeed[1]*suspect->moveSpeed[1]) : 0;
		c.suspectSlowTicks=pursuit::confirm(c.suspectSlowTicks,1,suspect!=nullptr,speed);
		const bool moving=speed>=2;
		// CCarAI::FindPoliceCarSpeedForWantedLevel and MellowOutChaseSpeed.
		// Shared AI uses metres/sec, DS vehicle velocities use metres per 50 Hz tick.
		const int stars=player::g.wantedLevel;
		const float cruise=pursuit::cruiseSpeed(stars,c.h.maxFlatVelocity);
		const float dz=player::g.z-v.pos[2];
		const float pursuitSpd=pursuit::chaseSpeed(cruise,stars,sqrtf(tx*tx+ty*ty+dz*dz),
		        suspect!=nullptr,suspect ? speed : player::g.speed)/50.f;
		const float lead=moving ? 50.f*pursuit::intercept(dist,pursuitSpd*50.f,speed,v.modelId==523) : 0;
		const float ax=tx+(suspect ? suspect->moveSpeed[0]*lead : 0.f);
		const float ay=ty+(suspect ? suspect->moveSpeed[1]*lead : 0.f);
		if (v.modelId==523 && dist>5.5f && (moving || dist>8.5f)) {
			const float bend=fabsf(ax*v.right[0]+ay*v.right[1])/dist;
			c.goalSpeed=fminf(pursuitSpd,fmaxf(dist*.014f,.065f))/(1.f+bend);
			steerTo(c,physics,ax,ay,bend);
			return;
		}
		const float wantH = atan2f(-ax, ay);
		float angle = wantH - heading(v);
		while (angle > 3.14159265f) angle -= 6.2831853f;
		while (angle < -3.14159265f) angle += 6.2831853f;
		const bool approach=moving || dist>8.5f;
		c.pad = {};
		c.pad.steer = trafficSteer(-angle * 1.4f, 1.0f);
		if (approach) {
			if (v.speedFwd<pursuitSpd) c.pad.accel = 1.0f;
			else if (v.speedFwd>pursuitSpd+.01f) c.pad.brake = .2f;
		} else {
			c.pad.brake = 0.8f;
			if (pursuit::dismount(v.mods.engineBroken,suspect!=nullptr,suspect && suspect->up[2]<0,
			        c.suspectSlowTicks,0,dist,v.pos[2]-player::g.z,50.f*fabsf(v.speedFwd)) && !peds::copNear(v.pos[0], v.pos[1], 10.0f)) {
				const float x = v.pos[0] + v.right[0] * 2.f, y = v.pos[1] + v.right[1] * 2.f;
				const auto* zone = peddata::zoneAt(x, y);
				if (!zone || !zone->noCops) peds::deployOfficer(x, y, v.pos[2]);
			}
		}
		if (!physics) {
			const float sp = approach && !v.mods.engineBroken ? pursuitSpd : 0.0f;
			const float h = heading(v) + trafficSteer(angle, 0.04f);
			const float sn = sinf(h), cs = cosf(h);
			v.fwd[0] = -sn; v.fwd[1] = cs; v.right[0] = cs; v.right[1] = sn;
			v.pos[0] += v.fwd[0] * sp*(50.f/60.f); v.pos[1] += v.fwd[1] * sp*(50.f/60.f);
			v.moveSpeed[0] = v.fwd[0] * sp; v.moveSpeed[1] = v.fwd[1] * sp;
			v.speedFwd = sp;
			pull(c);
		}
		return;
	}
	const peddata::PathNode* a = peddata::roadNode(c.roadFrom);
	const peddata::PathNode* b = peddata::roadNode(c.roadTo);
	if (!roadOpen(a) || !allowedLink(v,a,b)) {
		c.committed=false;
		c.passTarget=0;
		c.queue.ticks=0;
		if (roadOpen(a) && b && (v.avoidTransitions || !roadOpen(b)) && !c.blockedTicks) {
			const int to=chooseRoad(c,-1,c.roadFrom);
			if (to>=0) { c.roadTo=to; c.roadNext=-1; c.blockedTicks=0; }
			else c.blockedTicks=1;
		} else if (!v.scriptOwned && ++c.blockedTicks>=90) {
			// Allow paging to catch up before looking for another open link.
			float x,y;
			c.blockedTicks=0;
			if (wanderTarget(int(&c-g_cars),true,x,y)) c.roadNext=-1;
		}
		c.pad = {};
		c.pad.handbrake = true;
		if (!physics && v.speedFwd!=0) {
			v.speedFwd=v.moveSpeed[0]=v.moveSpeed[1]=0;
			pull(c);
		}
		return;
	}
	if (!c.route.segment(*a, *b)) { nextRoad(c); return; }
	if (!physics && !v.noCollision) {
		const float target = c.route.height(*a, *b, v.pos[0], v.pos[1]) + TrafficRoute::surfaceOffset + c.rideHeight;
		v.pos[2] += clampf(target - v.pos[2], -.1f, .1f);
		c.roadPose = true;
	}
	const float shift=v.lane.scale()-1.f;
	float tx=c.route.targetX+shift*c.route.laneX-v.pos[0];
	float ty=c.route.targetY+shift*c.route.laneY-v.pos[1];
	const float distance2 = tx * tx + ty * ty;
	if (distance2 < 9.0f) { nextRoad(c); return; }
	if (!roadOpen(peddata::roadNode(c.roadNext))) c.roadNext = (int16_t)chooseRoad(c, c.roadFrom, c.roadTo);
	float limit=1.f;
	int skip=-1;
	if (!v.scriptOwned && !c.escapeTicks && !v.siren) {
		limit=junctionLimit(c,*b,distance2,timing::vblanks());
		c.junctionWait=limit<1.f;
		if (c.junctionWait) c.passTarget=0;
		else if (bypass(c,tx,ty,distance2)) {
			skip=c.passTarget-1;
			limit=fminf(limit,.095f);
		}
		// Sample once per four physics ticks, retaining the result between scans.
		if (!(c.pedestrianWait&7)) c.pedestrianWait=peds::inDrivingLane(v) ? 12 : 4;
		if (c.pedestrianWait&8) limit=0;
		--c.pedestrianWait;
	}
	const float corner = skip>=0 ? 0.f : c.route.lookAhead(peddata::roadNode(c.roadNext), distance2, tx, ty);
	steerTo(c, physics, tx, ty, corner,limit,skip);
}

void step() {
	const int area = world::area();
	// Street traffic remains outside. Do not integrate an indoor car until
	// the new collision window has caught up with the player.
	if (area) {
		if (col::available() && col::nearPending()) return;
		bool any = false;
		for (const auto& c : g_cars) {
			if (c.v.status != STATUS_FREE && c.placed && c.v.inArea(area)) { any = true; break; }
		}
		if (!any) return;
	}
	const u32 t0 = timing::ticks();
	const int repairing=scm_host::garages().repairing;
	uint16_t awake = 0;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.inArea(area) || v.playback || v.linked || v.held()) continue;
		if (v.cls==CLS_PLANE) {
			if (v.gearUp && v.gearTravel<Vehicle::gearTicks) ++v.gearTravel;
			if (!v.gearUp && v.gearTravel) --v.gearTravel;
			if (v.bellyCooldown) --v.bellyCooldown;
		}
		if (!c.placed) continue;
		if (i==repairing || i==workshop().car) { holdPosition(i); continue; }
		// Advance coaches after every head, even when a coach owns a lower slot.
		if (c.locomotive) continue;
		if (c.escapeTicks) --c.escapeTicks;
		if (c.anchored || (area && (v.cls == CLS_TRAIN || (v.npcDriver && !v.scriptDriver)))) continue;
		const bool remote = player::vehicleId() == i;   // driven / remote-controlled: always simulated
		if (v.scriptFlight && !remote && v.status != STATUS_WRECKED) {
			c.rotorAngle += c.rotorSpeed * 6;
			if (c.rotorAngle > fx::fromFloat(6.2831853f)) c.rotorAngle -= fx::fromFloat(6.2831853f);
			continue;
		}
		if (v.temporary.ticks && !remote && (v.scriptDriver || v.npcDriver)) {
			v.temporary.controls(c.pad,v.speedFwd);
			v.asleep=false;
			c.fakePhysics=0;
			if (v.noCollision || (inRange(v) && col::available())) { physStep(c); ++awake; }
			else distantAction(c);
			v.temporary.tick();
			continue;
		}
		if (v.noCollision && v.cls!=CLS_TRAIN && !v.scriptDriver && !v.npcDriver) {
			physStep(c);
			++awake;
			continue;
		}
		if (v.scriptDriver && !remote && v.cls==CLS_BOAT) {
			const bool physics=inRange(v) && col::available();
			pilotBoat(c,physics);
			if (physics) { physStep(c); ++awake; }
			continue;
		}
		if (v.scriptDriver && !remote) {
			const bool physics = v.noCollision || (inRange(v) && col::available());
			const float dx = c.goalX - v.pos[0], dy = c.goalY - v.pos[1];
			const float radius=scm::arrivalRadius(c.driveMode);
			if (c.goalSpeed > 0.f && dx * dx + dy * dy > radius*radius) {
				steerTo(c, physics, dx, dy, 0.f);
			} else {
				c.goalSpeed = 0.f;
				c.pad = {};
				c.pad.handbrake = true;
				if (v.speedFwd > 0.02f) c.pad.brake = 1.f;
				if (!physics && v.speedFwd != 0.f) {
					v.speedFwd = v.moveSpeed[0] = v.moveSpeed[1] = v.moveSpeed[2] = 0.f;
					pull(c);
				}
			}
			if (!physics) continue;
		} else if ((v.npcDriver || v.scriptDriver) && remote) {
			// The approach already owns this car. Stop instead of replaying
			// the last traffic input. Brake becomes reverse near zero speed.
			c.pad = {};
			c.pad.handbrake = true;
			if (v.speedFwd > 0.02f) c.pad.brake = 1.0f;
		} else if (v.npcDriver) {
			bool physics = v.noCollision || (inRange(v) && col::available());
			// Transfer to suspension only on a nearby, loaded road deck.
			if (physics && c.roadPose && !v.noCollision) {
				const float z = v.pos[2] - c.rideHeight;
				col::Hit floor;
				physics = col::groundAt(v.pos[0], v.pos[1], z + 1.f, z - 1.5f, floor) && floor.nz > .55f;
				if (physics) {
					v.pos[2] = floor.z + c.rideHeight;
					v.moveSpeed[2] = 0.f;
					pull(c);
					c.roadPose = false;
				}
			}
#ifdef SANOPENDREAS_ASMTEST
			const u32 start = timing::ticks();
#endif
			driveTraffic(c, physics);
#ifdef SANOPENDREAS_ASMTEST
			s_stats.trafficTicks += timing::ticks() - start;
			++s_stats.trafficCalls;
			s_stats.trafficPhysics += physics;
#endif
			if (!v.npcDriver || !physics) continue;
		}
		if (!remote && !v.noCollision && v.cls != CLS_TRAIN && (!inRange(v) || !col::available())) continue;
		if (v.asleep && !remote) continue;
		physStep(c);
		if (v.npcDriver && v.inWater && v.cls!=CLS_BOAT && cabinSubmerged(v)) ejectDriver(i,false);
		awake++;
	}
	if (!area) for (auto& c:g_cars) {
		const auto& v=c.v;
		if (!c.locomotive || v.status==STATUS_FREE || !v.inArea(area) || !c.placed ||
		    v.playback || v.linked || v.held() || v.asleep) continue;
		physStep(c);
		++awake;
	}
#ifdef SANOPENDREAS_ASMTEST
	const u32 pairStart = timing::ticks();
#endif
	// physStep already consumed world impacts. Keep just the strongest
	// vehicle impulse per car, including contacts with sleeping cars.
	uint8_t hitBy[MAX] = {};
	for (auto& c : g_cars) c.impactJ = 0;
	for (int a = 0; a < MAX; a++)
		for (int b = a + 1; b < MAX; b++) {
			Car& A = g_cars[a];
			Car& B = g_cars[b];
			if (A.v.status == STATUS_FREE || B.v.status == STATUS_FREE || !A.placed || !B.placed) continue;
			if (!A.v.inArea(area) || !B.v.inArea(area)) continue;
			if (A.v.noCollision || B.v.noCollision || A.v.playback || B.v.playback || A.v.linked || B.v.linked ||
			    A.v.collisionLoad.frames || B.v.collisionLoad.frames || (A.v.frozen && B.v.frozen)) continue;
			if (A.v.cls == CLS_TRAIN && B.v.cls == CLS_TRAIN) continue;
			if (A.v.asleep && B.v.asleep) continue;
			const auto beforeA = A.impactJ, beforeB = B.impactJ;
			physPair(A, B);
			if (A.impactJ > beforeA) hitBy[a] = b + 1;
			if (B.impactJ > beforeB) hitBy[b] = a + 1;
		}
	for (int i = 0; i < MAX; ++i) {
		if (!hitBy[i]) continue;
		Car& c = g_cars[i];
		c.speedFwd = fx::dot(c.move, c.fwd);
		publish(c);
		if (c.v.modelId==441 && player::vehicleId()==i && player::hiddenInVehicle() &&
		    scm_host::rules().controls.rcContact && g_cars[hitBy[i]-1].v.cls==CLS_AUTOMOBILE)
			blowUp(i);
		vehicleDamage(c, hitBy[i] - 1);
		c.impactJ = 0;
	}
#ifdef SANOPENDREAS_ASMTEST
	s_stats.totalPairUs += timing::usSince(pairStart);
#endif
	// debris (CObject flying panels): gravity, tumble, bounce on the ground
	for (Debris& d : s_debris) {
		if (area || !d.used) continue;
		const float dt = 1.0f / 60.0f;
		d.life -= dt;
		if (d.life <= 0.0f || !vehmdl::ready(d.model)) { d.used = false; continue; }
		d.vel[2] -= 9.8f * dt * 2.0f;
		const float z0 = d.pos[2];
		madd(d.pos, d.vel, dt);
		const float w[3] = { d.w[0] * dt, d.w[1] * dt, d.w[2] * dt };
		for (int r = 0; r < 3; r++) {
			float t[3];
			cross(w, d.r + r * 3, t);
			for (int q3 = 0; q3 < 3; q3++) d.r[r * 3 + q3] += t[q3];
		}
		normalise(d.r + 3);
		cross(d.r + 3, d.r + 6, d.r);
		normalise(d.r);
		cross(d.r, d.r + 3, d.r + 6);
		col::Hit h;
		if (d.vel[2] < 0.0f && col::groundAt(d.pos[0], d.pos[1], z0 + 0.3f, d.pos[2] - 0.05f, h)) {
			d.pos[2] = h.z + 0.05f;
			d.vel[2] = -d.vel[2] * 0.3f;
			d.vel[0] *= 0.6f;
			d.vel[1] *= 0.6f;
			for (float& x : d.w) x *= 0.5f;
		}
	}
	s_stats.awake = awake;
	s_stats.stepUs = timing::usSince(t0);
	s_stats.queryUs = timerTicks2usec(g_colTicks);
#ifdef SANOPENDREAS_ASMTEST
	++s_stats.steps;
	s_stats.totalStepUs += s_stats.stepUs;
	s_stats.totalQueryUs += s_stats.queryUs;
	s_stats.totalAwake += awake;
#endif
	g_colTicks = 0;
}

static unsigned s_trainDelay;

static void spawnRandomTrain() {
	const auto& rules = scm_host::rules();
	if (!rules.randomTrains || world::area() || cutscene::active()) return;
	if (s_trainDelay) { --s_trainDelay; return; }
	if (count() >= MAX - 2) return;
	for (const auto& c : g_cars)
		if (c.v.status != STATUS_FREE && c.v.cls == CLS_TRAIN) return;
	int track;
	float dist, pos[3];
	if (!trainApproach(player::g.x, player::g.y, player::g.z, track, dist, pos)) return;
	s_trainDelay = 90;
	int model = 537 + (rand() & 1);
	if (rules.traffic.blocked(model)) model = model == 537 ? 538 : 537;
	if (rules.traffic.blocked(model)) return;
	const int index = vehdata::findModel(model);
	if (index < 0 || vehdata::type(index) != vehdata::VEH_TRAIN) return;
	const int id = spawn(index, pos[0], pos[1], pos[2], 0.f);
	if (id < 0) return;
	auto& c = g_cars[id];
	c.ambientTrain = true;
	c.stationStops = track==0;
	c.trainType = model==538 ? 1 : 0;
	c.track = track;
	c.trackDist = dist;
	c.v.engineOn = true;
	c.v.handbrake = false;
	// An ambient consist can use one coach while retaining two free slots.
	const int coach=scm::trainModel(c.trainType,1);
	if (count()<MAX-2 && !rules.traffic.blocked(coach)) {
		const int child=spawn(vehdata::findModel(coach),pos[0],pos[1],pos[2],0.f);
		if (child>=0) linkCarriage(child,id,1);
	}
	s_trainDelay = 900 + rand() % 600;
}

bool officerReady(int active) { return response.patrol(active); }
bool helicopterReady() { return response.flight(); }

static uint32_t s_trafficFrame;
static uint16_t s_trafficPhase;

// CSetPiece::TryToGenerateCopCar. Reuse a distant patrol when ordinary
// dispatch already filled the quota. Never move an existing vehicle by warp.
bool dispatchPatrol(int type,float x,float y,float tx,float ty) {
	using P=scm::WorldEvents::Piece;
	const auto& rules=scm_host::rules();
	const int quota=rules.pursuitCars(player::g.wantedLevel);
	if (!quota || world::area()) return false;
	int active=0,id=-1;
	float best=36.f*36.f;
	bool clear=true;
	for (int i=0;i<MAX;++i) {
		const auto& c=g_cars[i];
		const auto& v=c.v;
		if (v.status==STATUS_FREE || !v.inArea(0)) continue;
		const float dx=x-v.pos[0],dy=y-v.pos[1],d2=dx*dx+dy*dy;
		if (d2<25.f) clear=false;
		if (!v.npcDriver || !v.policePursuit || v.status==STATUS_WRECKED || v.health<250.f || v.mods.engineBroken) continue;
		++active;
		if (c.pieceTicks || !c.placed || v.scriptOwned || v.playerOwned || v.scriptDriver ||
		    v.held() || c.roadblock || v.playback || v.cls!=CLS_AUTOMOBILE || i==player::vehicleId()) continue;
		const float px=v.pos[0]-player::g.x,py=v.pos[1]-player::g.y;
		if (d2<best && px*px+py*py>16.f*16.f) { id=i; best=d2; }
	}
	if (clear && active<quota && count()<MAX-1 && !rules.traffic.blocked(596)) {
		const int index=vehdata::findModel(596);
		const float pos[]={x,y,player::g.z};
		RoadCandidate node{};
		if (index>=0 && nearbyRoads(pos,18.f,&node,1)) {
			const auto* a=peddata::roadNode(node.index);
			int to=-1;
			float alignment=-FLT_MAX;
			for (int k=0;k<a->numLinks;++k) {
				const int link=peddata::roadLink(a,k);
				const auto* b=peddata::roadNode(link);
				if (!roadOpen(b)) continue;
				const float dot=(roadX(b)-roadX(a))*(tx-x)+(roadY(b)-roadY(a))*(ty-y);
				if (dot>alignment) { alignment=dot; to=link; }
			}
			if (to>=0) {
				float z=peddata::nodeZ(a);
				col::Hit ground{};
				if (col::groundAt(x,y,z+2.f,z-3.f,ground)) z=ground.z-TrafficRoute::surfaceOffset;
				const int fresh=spawn(index,x,y,z,atan2f(x-tx,ty-y));
				if (fresh>=0) {
					id=fresh;
					auto& c=g_cars[id];
					c.v.npcDriver=c.v.policePursuit=c.v.engineOn=true;
					c.v.handbrake=false;
					c.roadFrom=node.index;
					c.roadTo=to;
					c.trafficBorn=s_trafficFrame;
					++s_stats.spawned;
				}
			}
		}
	}
	if (id<0) return false;
	auto& c=g_cars[id];
	c.pieceTicks=240;
	c.pieceType=type;
	c.goalX=tx; c.goalY=ty;
	c.goalSpeed=type==P::AlleySlow ? .065f : (type==P::AlleyMedium || type==P::Intercept) ? .12f : .18f;
	return true;
}

static bool sendUnit(int model,float x,float y,float z,bool automatic) {
	if (world::area() || !scm::TrafficRules::emergencyModel(model)) return false;
	const int index=vehdata::findModel(model);
	if (index<0) return false;
	const float pos[]={x,y,z};
	RoadCandidate nodes[8];
	const int count=nearbyRoads(pos,100.f,nodes,8);
	// Sample links as well as nodes. A long street can have its nearest
	// endpoint behind the incident and the next one a full block away.
	float best=FLT_MAX,px=0,py=0,pz=0,angle=0;
	int from=-1,to=-1;
	for (int i=0;i<count;++i) {
		const auto* a=peddata::roadNode(nodes[i].index);
		for (int k=0;k<a->numLinks;++k) {
			const int link=peddata::roadLink(a,k);
			const auto* b=peddata::roadNode(link);
			if (!roadOpen(b)) continue;
			const float dx=roadX(b)-roadX(a),dy=roadY(b)-roadY(a),len2=dx*dx+dy*dy;
			if (len2<1.f) continue;
			const float project=((x-roadX(a))*dx+(y-roadY(a))*dy)/len2;
			const float approach=(automatic ? 16.f : 7.f)/sqrtf(len2);
			for (int side=-1;side<=1;++side) {
				const float t=clampf(project+side*approach,0.f,1.f);
				const float sx=roadX(a)+t*dx,sy=roadY(a)+t*dy;
				const float sz=peddata::nodeZ(a)+t*(peddata::nodeZ(b)-peddata::nodeZ(a));
				const float d2=(sx-x)*(sx-x)+(sy-y)*(sy-y);
				if (fabsf(sz-z)>3.5f || (automatic && (d2<144 || d2>2025))) continue;
				const float score=d2+4.f*(sz-z)*(sz-z);
				if (score>=best) continue;
				const float ax=player::g.x-sx,ay=player::g.y-sy;
				if (ax*ax+ay*ay>80.f*80.f || ax*ax+ay*ay<36.f) continue;
				bool busy=false;
				for (const auto& c:g_cars) {
					const auto& v=c.v;
					if (v.status==STATUS_FREE || !v.inArea(0) || fabsf(v.pos[2]-sz)>3.f) continue;
					const float ox=v.pos[0]-sx,oy=v.pos[1]-sy;
					if (ox*ox+oy*oy<36.f) { busy=true; break; }
				}
				if (busy) continue;
				best=score;
				px=sx; py=sy; pz=sz;
				const bool reverse=t>project;
				from=reverse ? link : nodes[i].index;
				to=reverse ? nodes[i].index : link;
				angle=d2>4.f ? atan2f(px-x,y-py) : atan2f(-dx,dy);
			}
		}
	}
	if (from<0) return false;
	const int id=spawn(index,px,py,pz,angle);
	if (id<0) return false;
	auto& c=g_cars[id];
	c.roadFrom=from; c.roadTo=to;
	c.v.npcDriver=c.v.siren=c.v.engineOn=true;
	c.goalX=x; c.goalY=y; c.goalZ=z; c.goalSpeed=.145f;
	vehmdl::get(c.v.model)->dispatch=true;
	c.responseTicks=900;
	c.automaticCall=automatic;
	c.v.handbrake=false;
	c.trafficBorn=s_trafficFrame;
	++s_stats.spawned;
	return true;
}

bool spawnEmergency(int model,float x,float y,float z) {
	return sendUnit(model,x,y,z,false);
}

// CCarCtrl::GenerateEmergencyServicesCar. Keep a slot for mission vehicles.
static uint32_t nextCall, lastAmbulance;
static constexpr uint32_t AmbulanceInterval=60*60; // VBlanks, independent of render FPS
static bool ambulanceAvailable(bool occupied,uint32_t now) {
	return !occupied && now-lastAmbulance>=AmbulanceInterval;
}
static int nearbyIncident(float* pos) {
	const auto& r=scm_host::rules();
	if (!r.traffic.emergency || world::area() || count()>=MAX-1 ||
	    !scm_host::host().ambientEvents() ||
	    !scm_host::controlOn()) return 0;
	const auto& g=player::g;
	int fire=-1;
	bool ambulanceOnRoad=false;
	for (int i=0;i<MAX;++i) {
		const auto& c=g_cars[i];
		const auto& v=c.v;
		if (v.status==STATUS_FREE || !v.inArea(0)) continue;
		if (c.responseTicks) return 0;
		if (v.modelId==416 && v.npcDriver && v.status!=STATUS_WRECKED) ambulanceOnRoad=true;
		if (!c.placed || v.hidden || v.scriptOwned || fabsf(v.pos[2]-g.z)>5.f) continue;
		const float x=v.pos[0]-g.x,y=v.pos[1]-g.y;
		if (x*x+y*y<32.f*32.f && onFire(i)) fire=i;
	}
	if (fire>=0) {
		if (r.traffic.blocked(407)) return 0;
		memcpy(pos,g_cars[fire].v.pos,3*sizeof(float));
		return fire+1;
	}
	int patient=-1;
	if (r.traffic.blocked(416) || !ambulanceAvailable(ambulanceOnRoad,timing::vblanks()) ||
	    !peds::patientNear(g.x,g.y,g.z,25.f,pos,&patient)) return 0;
	return -(patient+1);
}

static void emergencyDispatch() {
	float pos[3];
	const int incident=nearbyIncident(pos);
	if (!response.ready(incident) || (int32_t)(s_trafficFrame-nextCall)<0) return;
	const bool fire=incident>0;
	const int model=fire ? 407 : 416;
	const bool sent=sendUnit(model,pos[0],pos[1],pos[2],true);
	if (sent) {
		response.ready(0);
		if (!fire) lastAmbulance=timing::vblanks();
	}
	nextCall=s_trafficFrame+(sent ? 300 : 30);
}

static void spawnTraffic(bool civilians = true, bool patrols = true) {
	if (world::area() || !peddata::numRoadNodes()) return;
	const auto& rules = scm_host::rules();
	const int wanted = player::g.wantedLevel;
	const auto* here = peddata::zoneAt(player::g.x, player::g.y);
	const int quota = here && here->noCops ? 0 : rules.pursuitCars(wanted);
	int pursuing = 0, shared = -1;
	const int limit = rules.trafficLimit();
	int traffic = 0;
	// CCarCtrl::GenerateOneRandomCar: share civilian models across instances.
	// Keep two vehicle slots free and limit civilian traffic to two model slots.
	bool civilian[MAX_MODELS] = {};
	for (const Car& c : g_cars) {
		const Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.npcDriver) continue;
		if (c.responseTicks) continue;
		if (!v.policePursuit) {
			if (!v.scriptOwned && !v.scriptDriver && !v.playerOwned && !c.roadblock && !c.ambientTrain)
				++traffic;
			if (randomTrafficModel(v.modelId)) civilian[v.model] = true;
		}
		else if (v.status != STATUS_WRECKED && v.health >= 250.f && !v.mods.engineBroken) {
			++pursuing;
			if (!rules.traffic.blocked(v.modelId) && (v.modelId != 523 || rules.copsOnBikes))
				shared = v.vehIndex;
		}
	}
	const bool dispatch = patrols && pursuing < quota && response.patrol(pursuing);
	const bool thin = !dispatch && traffic > limit;
	const bool full = count() >= MAX - 2;
	if (!dispatch && !thin && (!civilians || traffic == limit || full)) return;
	if (dispatch && count() >= MAX) return;
	int replace = -1;
	if (thin || full) {
		float farthest = 22.f * 22.f;
		for (int i = 0; i < MAX; ++i) {
			const Car& c = g_cars[i];
			const Vehicle& v = c.v;
			if (v.status != STATUS_PHYSICS || !v.npcDriver || v.policePursuit || v.scriptOwned ||
			    v.scriptDriver || v.playerOwned || i == player::vehicleId() || c.roadblock || vigilante::target(i) ||
			    c.ambientTrain || c.responseTicks || v.playback || v.held()) continue;
			const float dx = v.pos[0] - player::g.x, dy = v.pos[1] - player::g.y;
			const float d2 = dx * dx + dy * dy;
			if (d2 <= farthest || peds::visible(v.pos[0], v.pos[1], v.pos[2]+1.f, 3.5f)) continue;
			farthest = d2;
			replace = i;
		}
		// Thin excess ambient traffic gradually, never in view or near CJ.
		if (replace < 0) return;
		if (thin) {
			remove(replace);
			return;
		}
	}
	s_stats.trafficAttempts++;
	int cand[64], nc = 0;
	openRoads<true>(player::g.x, player::g.y, 72.0f, [&](int i, const auto*) {
		if (nc < 64) cand[nc] = i;
		else {
			const int j = rand() % (nc + 1);
			if (j < 64) cand[j] = i;
		}
		nc++;
		return true;
	});
	s_stats.trafficCandidates = (uint16_t)nc;
	const int attempts = nc < 24 ? nc : 24;
	// Prefer roads feeding into the view. Keep a fallback for sparse networks.
	int best = -1, from = -1, to = -1;
	float x = 0, y = 0, z = 0, headingX = 0, headingY = 0;
	for (int tryNode = 0; tryNode < attempts; tryNode++) {
		const int remaining = (nc < 64 ? nc : 64) - tryNode;
		const int pick = rand() % remaining;
		const int start = cand[pick];
		cand[pick] = cand[remaining - 1];
		const peddata::PathNode* a = peddata::roadNode(start);
		const int end = peddata::roadLink(a, rand() % a->numLinks);
		const peddata::PathNode* b = peddata::roadNode(end);
		if (!roadOpen(b) || !(b->flags >> 4) || !routeLink(a, b, 64 * 64)) continue;
		const float sx = roadX(b) - roadX(a), sy = roadY(b) - roadY(a);
		const float length = sqrtf(sx * sx + sy * sy);
		const float t = frand(0.2f, 0.8f);
		const float px = roadX(a) + sx * t + sy * 1.35f / length;
		const float py = roadY(a) + sy * t - sx * 1.35f / length;
		const float pz = (a->z + (b->z - a->z) * t) * 0.125f;
		const float dx = px - player::g.x, dy = py - player::g.y;
		const float d2 = dx * dx + dy * dy;
		if (d2 < 22.0f * 22.0f || d2 > 65.0f * 65.0f || fabsf(pz - player::g.z) > 12.0f) continue;
		const bool seen = peds::visible(px, py, pz + 1.0f, 2.5f);
		if (seen && d2 < 48.0f * 48.0f) continue;
		bool clear = true;
		const float spawnXY[] = {px, py};
		for (const Car& c : g_cars) {
			if (c.v.status == STATUS_FREE) continue;
			if (agentWithin(c.v.pos, spawnXY, 9.f)) { clear = false; break; }
		}
		if (!clear) continue;
		const bool approaching = dx * sx + dy * sy < 0;
		const float lead = 20.0f / length;
		const bool ahead = peds::visible(px + sx * lead, py + sy * lead, pz + 1.0f, 2.5f);
		if (dispatch) {
			const auto* zone = peddata::zoneAt(px, py);
			if (zone && zone->noCops) continue;
		}
		const int score = dispatch ? (approaching ? 4 : 0) + (!seen ? 2 : 0) + (d2 < 40.f*40.f)
		                           : (ahead ? 4 : 0) + (approaching ? 2 : 0) + (!seen ? 1 : 0);
		if (score <= best) continue;
		best = score;
		from = start; to = end;
		x = px; y = py; z = pz;
		headingX = sx; headingY = sy;
		if (best == 7) break;
	}
	if (best < 0) return;
	s_stats.trafficSpots++;
	const auto* zone = peddata::zoneAt(x, y);
	int index = shared;
	if (!dispatch) index = trafficModel(zone);
	else if (index < 0) {
		const int model = wanted >= 6 ? 432 : wanted >= 4 ? 490 : wanted == 3 ? 427 :
		                  rules.copsOnBikes && rand()%3 == 0 ? 523 : 596;
		if (!rules.traffic.blocked(model)) index = vehdata::findModel(model);
		if (index < 0) index = vehdata::findModel(596);
	}
	if (index < 0) { s_stats.trafficModelMiss++; return; }
	if (!dispatch && rules.traffic.forcedModel<0) {
		int busy = 0, numModels = 0, ready[MAX_MODELS], numReady = 0;
		for (int i = 0; i < MAX_MODELS; ++i) {
			const Model* m = vehmdl::get(i);
			if (!m || !m->refs) continue;
			++busy;
			if (!civilian[i]) continue;
			++numModels;
			if (m->state == STATE_READY) ready[numReady++] = m->vehIndex;
		}
		// A second DMDL needs contiguous staging space. Reuse the first
		// civilian model when STREAM is already fragmented.
		if (numModels >= 2 || (numModels && busy >= MAX_MODELS - 1) ||
		    (numReady && mem::stats(mem::REGION_STREAM).largestFree < 32 * 1024)) {
			if (!numReady) return;
			index = ready[rand() % numReady];
		}
	}
	const int model = vehdata::modelId(index);
	if (rules.traffic.blocked(model)) return;
	if (model==497 && !rules.policeHelis) return;
	if (model==523 && !rules.copsOnBikes) return;
	if (!rules.traffic.emergency && scm::TrafficRules::emergencyModel(model)) return;
	if (!dispatch && (!rules.randomCops || (zone && zone->noCops) ||
	    (wanted && rules.traffic.forcedModel<0)) && scm::TrafficRules::policeModel(model)) return;
	const int id = spawn(index, x, y, z, atan2f(-headingX, headingY));
	if (id < 0) { s_stats.trafficSpawnFail++; return; }
	Car& c = g_cars[id];
	c.roadFrom = (int16_t)from;
	c.roadTo = (int16_t)to;
	c.roadNext = -1;
	c.v.npcDriver = true;
	c.v.policePursuit = dispatch;
	if (!dispatch && !scm::TrafficRules::emergencyModel(model)) {
		const unsigned style=rand()&15;
		c.v.drivingStyle=style<8 ? 0 : style<12 ? 1 : style<14 ? 2 : 6;
	}
	// Do not discard a civilian if the patrol could not claim a model slot.
	if (replace >= 0) remove(replace);
	c.trafficBorn = s_trafficFrame;
	c.trafficSeen = false;
	s_stats.spawned++;
}

// a floor under the vehicle close to where it was asked for (the record under
// it is in the near list; the rest of the window may still be streaming)
static bool groundReady(const Vehicle& v) {
	if (v.cls == CLS_TRAIN || v.cls == CLS_BOAT || !inRange(v)) return v.cls == CLS_TRAIN;
	col::Hit h;
	return col::groundAt(v.pos[0], v.pos[1], v.pos[2] + 1.5f, v.pos[2] - 4.0f, h);
}

static bool collisionPending(Vehicle& v) {
	if (v.playback || v.status == STATUS_WRECKED || !v.inArea(world::area()) ||
	    v.cls == CLS_TRAIN || v.cls == CLS_BOAT) return false;
	if (col::inWindow(v.pos[0],v.pos[1]) && groundReady(v)) return false;
	return col::entityPending(v.pos[0],v.pos[1],v.pos[2],v.collisionLoad.ticket);
}

void loadCollision(int id, bool enabled) {
	auto* v = get(id);
	if (!v || (enabled && v->collisionLoad.frames)) return;
	v->collisionLoad.begin(enabled,enabled);
	if (enabled && !collisionPending(*v)) v->collisionLoad.tick(false);
}

bool waitingForCollision(int id) {
	const auto* v = get(id);
	if (!v || !v->inArea(world::area()) || v->playback || v->status == STATUS_WRECKED) return false;
	if (v->collisionLoad.mode != scm::CollisionLoad::Normal) return v->collisionLoad.frames != 0;
	// A normal spawn can already be waiting before the first SCM flag change.
	return !g_cars[id].placed && col::pendingAt(v->pos[0], v->pos[1]) && !groundReady(*v);
}

static void setupFromModel(Car& c) {
	Vehicle& v = c.v;
	const Model* m = vehmdl::get(v.model);
	c.hasDam = 0;
	for (int i = 0; i < m->numParts; i++)
		if (m->parts[i].variant == VAR_DAM) c.hasDam |= 1u << m->parts[i].comp;
	physSetup(c);
	publish(c);
	vehmdl::setColours(*vehmdl::get(v.model), 0, 0, false);
	c.placed = true;
	if (c.responseTicks || c.roadblock) peds::requestResponder(v.modelId);
	else if (v.npcDriver && !c.cutscene && !v.policePursuit && !(rand()&3))
		scm_host::addTrafficPassenger(int(&c-g_cars),rand());
	v.asleep = false;
	c.fakePhysics = 0;
}

bool placed(int id) { return get(id) && g_cars[id].placed; }

bool prepareCutscene(int id) {
	Vehicle* v = get(id);
	if (!v) return false;
	Car& c = g_cars[id];
	c.cutscene = true;
	if (!c.placed && vehmdl::ready(v->model)) setupFromModel(c);
	return c.placed;
}

void positionCutscene(int id, float x, float y, float z, const float right[3], const float fwd[3], const float up[3]) {
	Vehicle* v = get(id);
	if (!v) return;
	v->pos[0] = x; v->pos[1] = y; v->pos[2] = z;
	for (int k = 0; k < 3; k++) {
		v->right[k] = right[k];
		v->fwd[k] = fwd[k];
		v->up[k] = up[k];
	}
	pull(g_cars[id]);
}

void advanceCutsceneWheels(int id, float distMoved) {
	if (!get(id) || fabsf(distMoved) < 1e-4f || fabsf(distMoved) > 4.0f) return;
	Car& c = g_cars[id];
	const float r = c.wheelR[0] > fx::F(0.1) ? fx::toFloat(c.wheelR[0]) : 0.35f;
	const fx::q dRot = fx::fromFloat(distMoved / r);
	for (int i = 0; i < 4; i++) {
		c.wheelRot[i] += dRot;
		if (c.wheelRot[i] > fx::F(6.2831853)) c.wheelRot[i] -= fx::F(6.2831853);
		if (c.wheelRot[i] < -fx::F(6.2831853)) c.wheelRot[i] += fx::F(6.2831853);
	}
}

void updateInterior() {
	if (workshop().active()) closeWorkshop();
	const int area = world::area();
	bool serviced = false;
	for (int i=0; i<MAX; ++i) {
		auto& c = g_cars[i];
		auto& v = c.v;
		if (v.status == STATUS_FREE) continue;
		if (v.collisionLoad.frames) v.collisionLoad.tick(collisionPending(v));
		if (!v.inArea(area)) continue;
		if (!serviced) { vehmdl::update(); serviced = true; }
		if (c.placed || v.collisionLoad.frames) continue;
		const Model* m = vehmdl::get(v.model);
		if (!m || m->state == STATE_FAILED) { remove(i); continue; }
		if (m->state == STATE_READY && (v.frozen || v.exactPlacement || v.noCollision ||
		    v.collisionLoad.mode != scm::CollisionLoad::Normal || !col::nearPending() ||
		    groundReady(v) || ++c.placeWait > 240)) setupFromModel(c);
	}
}

// CRoadBlocks. At most one new car per streaming pass. Long lines can
// accept two cars, with enough separation for a full-size patrol car.
static bool placeBlock(const scm::Roadblocks::Line& line,int key) {
	const auto& g=player::g;
	const float len=sqrtf(line.dx*line.dx+line.dy*line.dy);
	const int slots=len>=11.f ? 2 : 1;
	const int model=line.type==2 ? 427 : 596;
	if (len<.1f || scm_host::rules().traffic.blocked(model)) return false;
	for (int part=0;part<slots;++part) {
		const float offset=slots==1 ? 0.f : (part ? 3.f : -3.f)/len;
		const float x=line.x+line.dx*offset,y=line.y+line.dy*offset;
		const float dx=x-g.x,dy=y-g.y;
		if (dx*dx+dy*dy>40.f*40.f || dx*dx+dy*dy<36.f || fabsf(line.z-g.z)>8.f) continue;
		bool busy=false;
		for (const auto& c:g_cars) {
			if (c.v.status==STATUS_FREE || !c.v.inArea(0)) continue;
			const float ax=c.v.pos[0]-x,ay=c.v.pos[1]-y;
			if ((c.roadblock==key && c.blockSide==part) ||
			    (ax*ax+ay*ay<25.f && fabsf(c.v.pos[2]-line.z)<3.f)) { busy=true; break; }
		}
		if (busy) continue;
		const int index=vehdata::findModel(model);
		if (index<0) return false;
		const int id=spawn(index,x,y,line.z+.6f,atan2f(-line.dx,line.dy));
		if (id<0) return false;
		auto& c=g_cars[id];
		vehmdl::get(c.v.model)->dispatch=true;
		c.roadblock=key;
		c.blockSide=part;
		c.blockGeneration=scm_host::rules().roadblocks.generation;
		c.v.siren=true;
		c.goalX=g.x; c.goalY=g.y;
		return true;
	}
	return false;
}

static constexpr int PatrolBarrier=255;
static uint32_t nextBarrier;
static bool roadPursuit() {
	const auto& r=scm_host::rules();
	return player::g.wantedLevel>=3 && r.pursuitCars(player::g.wantedLevel)>0;
}

static void serviceRoadblocks() {
	const auto& blocks=scm_host::rules().roadblocks;
	if (world::area() || count()>=MAX-1) return;
	for (int i=0;i<blocks.count; ++i)
		if (placeBlock(blocks.lines[i],i+1)) return;
	if (blocks.count || !roadPursuit() || !response.patrol(1) || !player::driving() ||
	    (int32_t)(s_trafficFrame-nextBarrier)<0 || !scm_host::controlOn()) return;
	const auto* v=get(player::vehicleId());
	if (!v || v->speedFwd<.1f) return;
	for (const auto& c:g_cars)
		if (c.v.status!=STATUS_FREE && c.roadblock==PatrolBarrier) return;
	nextBarrier=s_trafficFrame+60;
	float road[4];
	if (!closestRoad(v->pos[0]+30*v->fwd[0],v->pos[1]+30*v->fwd[1],v->pos[2],1,road)) return;
	const float dx=road[0]-v->pos[0],dy=road[1]-v->pos[1];
	const auto* zone=peddata::zoneAt(road[0],road[1]);
	if ((zone && zone->noCops) || dx*v->fwd[0]+dy*v->fwd[1]<20.f ||
	    fabsf(dx*v->right[0]+dy*v->right[1])>6.f || fabsf(road[2]-v->pos[2])>3.f) return;
	const float angle=road[3]*.017453293f;
	if (placeBlock({road[0],road[1],road[2],cosf(angle),sinf(angle),1},PatrolBarrier))
		nextBarrier=s_trafficFrame+600;
}

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_TRAFFICTEST)
void trafficTest(unsigned frame) {
	if (frame==1) cutscene::stop();
	if (frame==30) player::teleport(2520.f,-1729.f,14.f,0.f);
	static int peak,heads,junctions,matched;
	static int probe,impact,extra;
	if (frame==240) spawn(vehdata::findModel(492),player::g.x,player::g.y+6,player::g.z+1,0);
	if (frame==330) {
		for (auto& c:g_cars) {
			auto& v=c.v;
			if (!c.placed || v.status!=STATUS_PHYSICS || v.cls!=CLS_AUTOMOBILE || v.noCollision) continue;
			v.moveSpeed[0]=0; v.moveSpeed[1]=.12f; v.moveSpeed[2]=0;
			impact=peds::debugImpact(v);
			break;
		}
		removeAll();
		const_cast<scm::WorldRules&>(scm_host::rules()).carRate=0;
	}
	if (frame>60 && frame%15==0) {
		if (peak<s_signalCount) peak=s_signalCount;
		int visible=0;
		for (int i=0;i<s_signalCount;++i) visible+=s_signals[i].visible;
		if (heads<visible) heads=visible;
		int n=0,m=0;
		peddata::forRoadNodesNear(player::g.x,player::g.y,80.f,[&](int i) {
			const auto* node=peddata::roadNode(i);
			if (node && node->numLinks>=3) {
				++n;
				if (!trafficSignalNear(s_signals,s_signalCount,node)) return true;
				++m;
				if (frame!=330 || probe) return true;
				// Exercise both movement paths on the same streamed junction.
				auto& c=g_cars[0];
				c={};
				c.aiTraction=fx::ONE; // Match spawn defaults for kinematic acceleration.
				auto& v=c.v;
				v.npcDriver=true;
				v.pos[0]=roadX(node); v.pos[1]=roadY(node)-6.f; v.pos[2]=peddata::nodeZ(node);
				v.right[0]=v.fwd[1]=v.up[2]=1.f;
				c.roadTo=i;
				c.route.by=8;
				const float red=junctionLimit(c,*node,36,660);
				steerTo(c,true,0,6,0,red);
				if (!red && !c.pad.accel && c.pad.handbrake) probe|=1;
				steerTo(c,false,0,6,0,red);
				if (!v.speedFwd) probe|=2;
				const float green=junctionLimit(c,*node,36,0);
				steerTo(c,true,0,6,0,green);
				if (c.pad.accel>0 && !c.pad.handbrake) probe|=4;
				steerTo(c,false,0,6,0,green);
				if (v.speedFwd>0) probe|=8;
				if (c.committed && junctionLimit(c,*node,30,660)>0) probe|=16;
				// Two competing approaches without lights. One enters, one waits.
				const int savedCount=s_signalCount;
				s_signalCount=0;
				auto& other=g_cars[1];
				other={};
				c.placed=other.placed=true;
				c.committed=false;
				v.status=other.v.status=STATUS_PHYSICS;
				other.v.npcDriver=true;
				other.v.fwd[0]=1.f;
				other.v.pos[0]=roadX(node)-6.f;
				other.v.pos[1]=roadY(node);
				other.v.pos[2]=v.pos[2];
				other.roadTo=i;
				if (!junctionLimit(other,*node,36,0) && junctionLimit(c,*node,36,0)>0) probe|=32;
				c={};
				if (junctionLimit(other,*node,36,0)>0) probe|=64;
				other={};
				c.placed=other.placed=true;
				v.status=other.v.status=STATUS_PHYSICS;
				v.npcDriver=true;
				v.fwd[1]=other.v.fwd[1]=v.right[0]=other.v.right[0]=1;
				v.model=other.v.model=-1;
				other.v.pos[1]=8;
				c.queue.ticks=179;
				steerTo(c,true,0,40,0);
				if (c.queue.horn(0)) extra|=1;
				other.junctionWait=true;
				steerTo(c,true,0,40,0);
				if (!c.queue.ticks) extra|=2;
				setRouteSeed(0,17);
				const int to=chooseRoad(c,-1,i);
				setRouteSeed(0,17);
				if (to>=0 && chooseRoad(c,-1,i)==to) extra|=4;
				c={};
				other={};
				s_signalCount=savedCount;
			}
			return true;
		});
		if (n>junctions) junctions=n;
		if (m>matched) matched=m;
	}
	if (frame==360) if (auto* f=fopen("fat:/traffic.txt","w")) {
		fprintf(f,"impact=%d peak=%d heads=%d junctions=%d matched=%d probe=%d heap=%d trafficAI16=%d\n",impact,peak,heads,junctions,matched,probe,mem::check(),extra);
		fclose(f);
	}
}
#endif

#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMSERVICETEST)
void serviceTest(unsigned frame) {
	const auto& g=player::g;
	auto& rules=const_cast<scm::WorldRules&>(scm_host::rules());
	static int patient=-1,blocks,quiet,yielded,truck,ambulance,crew,bike,cleared,putOut;
	static int wreck=-1,rider=-1,hp,loaded,dispatchChecks,damageChecks;
	static unsigned offset, start, fireWait, medicalWait, deployed, treatedAt;
	static int closest=9999, contactTicks, patientTask, medicTask;
	static unsigned arrival;
	frame -= offset;
	if (frame>660) {
		static bool done;
		if (done) return;
		if (frame==661) {
			player::setWantedLevel(2);
			start=response.now;
		}
		const unsigned elapsed=response.now-start;
		for (const auto& c:g_cars)
			if (c.v.status!=STATUS_FREE && c.v.policePursuit) done=true;
		if (done || elapsed>=900) {
			if (auto* f=fopen("fat:/service.txt","a")) {
				fprintf(f,"arrival=%u closestCm=%d contactFrames=%d patientTask=%d medicTask=%d damagePass=%d treatedAt=%u firstPatrol=%u dispatched=%d heap=%d\n",arrival,closest,contactTicks,patientTask,medicTask,damageChecks,treatedAt,elapsed,done,mem::check());
				fclose(f);
			}
			done=true;
			player::setWantedLevel(0);
		}
		return;
	}
	// Leave the original service windows intact after the new dispatch delays.
	if ((frame==101 || frame==311) && response.now-start <
	    (frame==101 ? Dispatch::Fire : Dispatch::Medical)) {
		++offset;
		return;
	}
	static float startX,startY;
	if (frame==1) cutscene::stop();
	if (frame==35) {
		removeAll();
		rules.carRate=0;
		rules.roadblocks.add(g.x-6,g.y+12,g.z,g.x+6,g.y+12,g.z,1);
	}
	if (frame==80) {
		int a=-1,b=-1;
		for (int i=0;i<MAX;++i) if (get(i) && g_cars[i].roadblock) {
			if (a<0) a=i; else b=i;
			++blocks;
		}
		if (a>=0 && b>=0) {
			auto& c=g_cars[b];
			auto& u=g_cars[a].v;
			c.v.npcDriver=true;
			switchSiren(b,false);
			u.speedFwd=.1f;
			if (yieldSide(c)) ++yielded;
			switchSiren(a,false);
			if (!yieldSide(c)) ++yielded;
		}
		rules.roadblocks.clear();
	}
	if (frame==83) {
		cleared=1;
		for (const auto& c:g_cars) if (c.v.status!=STATUS_FREE && c.roadblock) cleared=0;
		wreck=spawn(vehdata::findModel(596),g.x,g.y+7,g.z,0);
	}
	if (frame==100 && get(wreck)) {
		auto& c=g_cars[wreck];
		auto& v=c.v;
		auto hit=[&]() {
			c.damageIntensity=150.f;
			vehicleDamage(c,-1);
			const float loss=1000.f-v.health;
			repair(wreck);
			return loss;
		};
		const float normal=hit();
		v.rules.flags|=scm::EntityRules::Strong;
		if (normal>0 && fabsf(hit()*3-normal)<.01f) damageChecks|=1;
		v.rules.flags&=~scm::EntityRules::Strong;
		rules.carsCanBeDamaged=false;
		burstTyre(wreck,0);
		if (!v.burst && hit()==0.f) damageChecks|=2;
		rules.carsCanBeDamaged=true;
		v.rules.flags|=scm::EntityRules::ProtectTyres;
		burstTyre(wreck,0);
		if (!v.burst) damageChecks|=4;
		v.rules.flags&=~scm::EntityRules::ProtectTyres;
		burstTyre(wreck,0);
		if (v.burst==1) damageChecks|=8;
		v.door[0]=1;
		damageComp(c,COMP_DOOR_LF,100.f);
		damageComp(c,COMP_DOOR_LF,100.f);
		if (v.dmg[COMP_DOOR_LF]==DMG_DAMAGED) damageChecks|=16;
		damageComp(c,COMP_DOOR_LF,2400.f);
		if (v.dmg[COMP_DOOR_LF]==DMG_MISSING && !v.door[0]) damageChecks|=32;
		repair(wreck);
		v.health=240;
		if (!v.burst && onFire(wreck)) damageChecks|=64;
		v.status=STATUS_WRECKED;
		c.wreckBurn=20000;
		if (onFire(wreck)) damageChecks|=128;
		start=response.now;
		rules.traffic.emergency=false;
		emergencyDispatch();
		quiet=count()==1;
		rules.traffic.emergency=true;
	}
	if (frame==310) {
		putOut=get(wreck) && !onFire(wreck);
		removeAll();
		nextCall=0;
		start=response.now;
		patient=peds::spawnNear(g.x,g.y,g.z);
		if (patient>=0) {
			peds::setScriptPedHealth(patient,45);
			peds::debugPlace(patient,g.x,g.y+4,g.z,0);
		}
	}
	for (const auto& c:g_cars) if (c.v.status!=STATUS_FREE && c.responseTicks) {
		if (c.v.modelId==407 && !truck) { truck=1; fireWait=response.now-start; }
		if (c.v.modelId==416 && !ambulance) { ambulance=1; medicalWait=response.now-start; }
		if (c.crewDeployed && c.v.modelId==416 && !deployed) deployed=response.now;
		if (c.crewDeployed) crew|=c.v.modelId==416 ? 2 : 1;
	}
	// Keep the test casualty at the scene through the approach and treatment.
	if (frame==311 && patient>=0) peds::debugPlace(patient,g.x,g.y+4,g.z,0);
	// The eight-second task starts at deployment, not when the call is made.
	if (deployed && !treatedAt && frame<=580) {
		peds::Info casualty{};
		arrival=deployed-start;
		if (peds::info(patient,casualty)) {
			patientTask=casualty.task;
			for (int i=0;i<peds::MAX;++i) {
				peds::Info medic{};
				if (!peds::info(i,medic) || medic.modelId!=274) continue;
				medicTask=medic.task;
				const float dx=medic.x-casualty.x,dy=medic.y-casualty.y;
				const int cm=int(100.f*sqrtf(dx*dx+dy*dy));
				if (cm<closest) closest=cm;
				if (medic.target==patient) ++contactTicks;
			}
		}
		if (casualty.health==100.f)
			treatedAt=response.now-deployed;
		else if (frame==580 && response.now-deployed<480) { ++offset; return; }
	}
	if (frame==580) {
		peds::Info info{};
		if (patient>=0) peds::info(patient,info);
		hp=(int)info.health;
		const uint32_t ready=lastAmbulance+AmbulanceInterval;
		if (!randomTrafficModel(416) && randomTrafficModel(400)) ++dispatchChecks;
		if (!ambulanceAvailable(false,ready-1) && ambulanceAvailable(false,ready)) ++dispatchChecks;
		if (!ambulanceAvailable(true,ready)) ++dispatchChecks;
		removeAll();
		// Another injury after the first vehicle despawns must not trigger a repeat call.
		if (ambulance && patient>=0) {
			peds::setScriptPedHealth(patient,45);
			nextCall=0;
			float pos[3];
			if (peds::patientNear(g.x,g.y,g.z,25.f,pos)) {
				emergencyDispatch();
				if (!count() && !nextCall) ++dispatchChecks;
			}
			peds::setScriptPedHealth(patient,hp);
		}
		if (scm_host::host().spawnEmergency(523,g.x+20,g.y+7,g.z)) {
			for (int i=0;i<MAX;++i) if (get(i) && get(i)->modelId==523) rider=i;
		}
	}
	if (frame==620 && get(rider)) loaded=vehmdl::get(get(rider)->model)->state;
	if (frame==620 && get(rider) && g_cars[rider].placed) {
		auto& c=g_cars[rider];
		finishCall(c);
		startX=c.v.pos[0]; startY=c.v.pos[1];
		player::setWantedLevel(1);
		c.v.policePursuit=true;
		rules.copsOnBikes=false;
		if (!pursuing(c.v)) ++bike;
		rules.copsOnBikes=true;
		if (pursuing(c.v)) ++bike;
	}
	if (frame==660) {
		const auto* v=get(rider);
		const bool moved=bike==2 && v && v->modelId==523 && hypotf(v->pos[0]-startX,v->pos[1]-startY)>1.f;
		if (auto* f=fopen("fat:/service.txt","w")) {
			fprintf(f,"fireWait=%u medicalWait=%u medicalChecks=%d ",fireWait,medicalWait,dispatchChecks);
			fprintf(f,"bikeSlot=%d state=%d blocks=%d cleared=%d yield=%d bikes=%d riderMoved=%d quiet=%d truck=%d fireOut=%d ambulance=%d crew=%d health=%d heap=%d\n",
			        rider,loaded,blocks,cleared,yielded,bike,moved,quiet,truck,putOut,ambulance,crew,hp,mem::check());
			fclose(f);
		}
		removeAll();
		player::setWantedLevel(0);
	}

}
#endif

// CGarage::IsEntityEntirelyInside. Test the projected body corners against
// both IPL axes, including a car whose centre has already crossed the door.
enum BayPosition { Outside, Across, Inside };
static BayPosition bayPosition(const scm::Garage& g,const Vehicle& v) {
	const int x=int(v.pos[0]*8), y=int(v.pos[1]*8), z=int(v.pos[2]*8);
	if (!v.inArea(0) || z<g.bottom || z>g.top || !g.near(x,y,24*8)) return Outside;
	const auto* m=vehmdl::get(v.model);
	if (!m || m->state!=STATE_READY) return g.contains(x,y,z) ? Across : Outside;
	int inside=g.contains(x,y,z);
	for (int k=0;k<4;++k) {
		const float a=(k&1)?m->bmax[0]:m->bmin[0], b=(k&2)?m->bmax[1]:m->bmin[1];
		inside+=g.contains(x+int(8*(a*v.right[0]+b*v.fwd[0])),y+int(8*(a*v.right[1]+b*v.fwd[1])),z);
	}
	return inside==5 ? Inside : inside ? Across : Outside;
}

static bool onThreshold(const scm::Garage& g,float x,float y,float z) {
	const int px=int(x*8), py=int(y*8), pz=int(z*8);
	const bool in=g.contains(px,py,pz);
	return in!=g.contains(px-5,py,pz) || in!=g.contains(px+5,py,pz) ||
	       in!=g.contains(px,py-5,pz) || in!=g.contains(px,py+5,pz);
}

static bool blocked(const scm::Garage& g) {
	if (!world::area() && onThreshold(g,player::g.x,player::g.y,player::g.z)) return true;
	for (const auto& c:g_cars)
		if (c.v.status!=STATUS_FREE && bayPosition(g,c.v)==Across) return true;
	for (int i=0;i<peds::MAX;++i) {
		peds::Info p;
		if (peds::info(i,p) && onThreshold(g,p.x,p.y,p.z)) return true;
	}
	return false;
}

static bool unlocked(const scm::Garage& g) {
	if (g.originalType==16 || g.door==scm::Garage::Open) return true;
	for (const auto& p:scm_host::host().pickups.points)
		if ((p.kind==scm::Pickups::Sale || p.kind==scm::Pickups::Locked) && p.live() &&
		    !p.area && g.near(int(p.x*8),int(p.y*8),32*8)) return false;
	return true;
}

// CGarages::StoreAndRemoveCarsForThisHideOut. Release the pool slot only
// behind a shut door. While parked, save the snapshot even before it shuts.
static void hideout(scm::Garages& bays,const scm::Garage& g,int slot,bool nearby) {
	auto& saved=bays.stored[slot];
	auto& tuning=bays.tuning[slot];
	auto remember=[&](const Vehicle& v) {
		tuning.charge=v.mods.boostTicks;
		memcpy(tuning.parts,v.mods.fitted,sizeof tuning.parts);
		tuning.paint=v.paintApplied ? v.paintIndex+1 : 0;
		tuning.third=v.mods.colour3;
		tuning.fourth=v.mods.colour4;
	};
	auto& live=bays.live[slot];
	if (auto* v=get(live-1)) {
		if (!g_cars[live-1].placed) return;
		if (v->status!=STATUS_PHYSICS || v->scriptOwned || v->npcDriver || v->health<250 ||
		    bayPosition(g,*v)!=Inside || player::vehicleId()==live-1) {
			live=0;
			saved={};
			tuning={};
			return;
		}
		saved.health=uint16_t(fminf(v->health,65535));
		saved.heading=int16_t(heading(*v)*4096);
		saved.primary=v->colPrim;
		saved.secondary=v->colSec;
		remember(*v);
		if (!nearby && !g.lift) remove(live-1);
		return;
	}
	if (!nearby) return;
	for (int i=0;i<MAX;++i) {
		const auto* v=get(i);
		if (!v) continue;
		const auto pos=bayPosition(g,*v);
		if (pos==Outside) continue;
		if (!saved.model && pos==Inside && g_cars[i].placed && v->playerOwned && !v->scriptOwned &&
		    !v->npcDriver && !v->scriptDriver && !v->linked && player::vehicleId()!=i &&
		    v->status==STATUS_PHYSICS && v->health>=250 &&
		    (v->cls==CLS_AUTOMOBILE || v->cls==CLS_BIKE) && fabsf(v->speedFwd)<.04f) {
			live=i+1;
			remember(*v);
			saved={uint16_t(v->modelId),uint16_t(fminf(v->health,65535)),int16_t(heading(*v)*4096),
			       v->colPrim,v->colSec};
		}
		return;
	}
	if (!saved.model || !g.lift || (s_trafficFrame&7)) return;
	const int index=vehdata::findModel(saved.model);
	if (index<0) return;
	const int id=spawn(index,g.centerX()/8.f,g.centerY()/8.f,g.bottom/8.f+1.f,saved.heading/4096.f);
	if (auto* v=get(id)) {
		live=id+1;
		v->playerOwned=true;
		v->freebies=false;
		v->health=saved.health;
		v->colPrim=saved.primary;
		v->colSec=saved.secondary;
		v->mods.boostTicks=tuning.charge;
		v->mods.colour3=tuning.third;
		v->mods.colour4=tuning.fourth;
		for (int k=0;k<17;++k)
			if (scm::partSlot(tuning.parts[k])==k) v->mods.fitted[k]=tuning.parts[k];
		setPaint(id,int(tuning.paint)-1);
	}
}

static Workshop s_shop;
static int s_departed=-1;
const Workshop& workshop() { return s_shop; }

int Workshop::price(int row) const {
	const auto* part=item(row);
	return part ? scm_host::vm().workshopPrice(*part) : row<2 ? 150 : 500;
}

bool Workshop::owned(int row) const {
	if (const auto* part=item(row)) {
		const int p=int(part->id)-999, slot=scm::partSlot(p);
		return slot>=0 && (base.parts[slot]==p || scm::pairedPart(base.parts[slot])==p);
	}
	if (row<2) return colour>=0 && (row || !base.paint) && (row ? base.secondary : base.primary)==colour;
	return row-1==base.paint;
}

static void captureFinish(const Vehicle& v) {
	auto& b=s_shop.base;
	b.primary=v.colPrim;
	b.secondary=v.colSec;
	b.paint=v.paintApplied ? v.paintIndex+1 : 0;
	b.charge=v.mods.boostTicks;
	memcpy(b.parts,v.mods.fitted,sizeof b.parts);
	memcpy(b.lift,v.mods.lift,sizeof b.lift);
}

static void restoreFinish(Vehicle& v) {
	const auto& b=s_shop.base;
	v.colPrim=b.primary;
	v.colSec=b.secondary;
	setPaint(s_shop.car,int(b.paint)-1);
	v.mods.boostTicks=b.charge;
	memcpy(v.mods.fitted,b.parts,sizeof b.parts);
	memcpy(v.mods.lift,b.lift,sizeof b.lift);
}

void closeWorkshop() {
	if (auto* v=get(s_shop.car)) restoreFinish(*v);
	s_shop={};
	s_departed=-1;
}

static void previewFinish(Vehicle& v) {
	auto& w=s_shop;
	restoreFinish(v);
	w.feedback=Workshop::Browse;
	if (w.colour>=0) {
		if (w.selected==0) { v.colPrim=w.colour; setPaint(w.car,-1); }
		else v.colSec=w.colour;
	} else if (const auto* part=w.item(w.selected)) {
		const int p=int(part->id)-999,slot=scm::partSlot(p);
		if (slot>=0 && !w.owned(w.selected)) {
			v.mods.fitted[slot]=p;
			if (slot==8) v.mods.boostTicks=p==10 ? 120 : p==9 ? 300 : 600;
		}
	} else if (w.selected>=2) setPaint(w.car,w.selected-2);
}

static void browseWorkshop(Vehicle& v) {
	auto& w=s_shop;
	const auto& in=input::get();
	const auto keys=in.frameDown;
	const bool tap=in.tapped && hud::screen()==hud::Screen::GAME;
	const int x=in.touchX,y=in.touchY;
	bool accept=(keys&input::PRIMARY) || (tap && y>=166 && x>=128);
	if ((keys&input::SECONDARY) || (tap && y>=166 && x<128)) {
		if (w.colour>=0) {
			w.colour=-1;
			previewFinish(v);
		} else {
			const int bay=w.bay;
			closeWorkshop();
			s_departed=bay;
		}
		return;
	}
	if (w.colour>=0) {
		int next=w.colour;
		if (tap && y>=22 && y<150) next=(y-22)/16*16+x/16;
		else if (keys&input::LEFT) next=(next+126)%127;
		else if (keys&input::RIGHT) next=(next+1)%127;
		else if (keys&(input::UP|input::DOWN)) {
			const int step=(keys&input::UP) ? 112 : 16;
			do next=(next+step)%128; while (next==127);
		}
		if (next<127 && next!=w.colour) { w.colour=next; previewFinish(v); }
	} else {
		int next=w.selected;
		if (tap && y>=22 && y<150) {
			const int row=w.first+(y-22)/16;
			if (row<w.count) { accept=row==next && row<2; next=row; }
		} else if ((keys&input::LEFT) || (tap && y>=150 && y<166 && x<128))
			next=next<Workshop::Rows ? 0 : next-Workshop::Rows;
		else if ((keys&input::RIGHT) || (tap && y>=150 && y<166 && x>=128))
			next=next+Workshop::Rows>=w.count ? w.count-1 : next+Workshop::Rows;
		else if (keys&input::UP) next=(next+w.count-1)%w.count;
		else if (keys&input::DOWN) next=(next+1)%w.count;
		if (next!=w.selected) {
			w.selected=next;
			w.first=next/Workshop::Rows*Workshop::Rows;
			previewFinish(v);
		}
		if (accept && next<2) {
			w.colour=next ? w.base.secondary : w.base.primary;
			if (w.colour>=127) w.colour=0;
			previewFinish(v);
			return;
		}
	}
	if (!accept) return;
	const auto* part=w.item(w.selected);
	const int p=part ? int(part->id)-999 : 0;
	const int pair=scm::pairedPart(p);
	if (w.owned(w.selected)) w.feedback=Workshop::Owned;
	else if (player::g.money<w.price(w.selected)) w.feedback=Workshop::Poor;
	else if ((p && (!upgrade(p) || (pair && !upgrade(pair)))) ||
	         (w.selected>=2 && !part && !vehmdl::paintReady(v.model,w.selected-2))) w.feedback=Workshop::Loading;
	else if (scm_host::vm().payWorkshop(part,w.price(w.selected))) {
		captureFinish(v);
		w.feedback=Workshop::Purchased;
		sfx::select_();
		return;
	}
	sfx::error();
}

static void visitWorkshop(int bay,const scm::Garage& g,int branch,Vehicle& v,int id) {
	if (s_departed==bay) return;
	if (s_shop.active()) { browseWorkshop(v); return; }
	if (g.lift!=g.Travel || fabsf(v.speedFwd)>=.04f || bayPosition(g,v)!=Inside ||
	    !scm_host::controlOn()) return;
	auto& w=s_shop;
	const int parts=scm::Vm::workshopParts(branch,v.modelId,w.items,40);
	if (!parts) {
		chud::showBanner(chud::BANNER_MISSION_PASSED,"MOD SHOP","CAR NOT SUPPORTED",0,0,90);
		s_departed=bay;
		return;
	}
	w.car=id;
	w.bay=bay;
	w.branch=branch;
	w.jobs=scm::paintCount(v.modelId);
	w.count=2+w.jobs+parts;
	captureFinish(v);
	holdPosition(id);
	sfx::select_();
}

static void updateGarages(int ticks) {
	auto& bays=scm_host::garages();
	const int x=int(player::g.x*8), y=int(player::g.y*8);
	bays.doors=bays.clear=0;
	const int driver=player::driving() ? player::vehicleId() : -1;
	auto* car=get(driver);
	int inside=-1;
	for (int i=0;i<bays.count;++i) {
		auto& g=bays.entries[i];
		const int slot=g.slot(), branch=g.workshop();
		if (!branch && !g.lift && !g.target && g.door!=g.Open && slot<0 && g.type!=g.Respray) continue;
		const bool near=!world::area() && g.near(x,y,(slot>=0 ? 15 : branch ? 32 : 24)*8);
		const bool active=!g.inactive && (branch || g.type!=g.Respray || !bays.noSprays);
		const bool home=slot>=0 && near && active && g.door!=g.Closed && unlocked(g);
		bool raise=g.door==g.Open;
		if (g.door==g.Auto) {
			raise=home || ((branch || g.type==g.Respray) && near);
			if (g.target && g.type!=g.Respray) {
				const auto* v=get(scm_host::garageVehicle(g.target));
				raise=v && v->status!=STATUS_WRECKED && g.near(int(v->pos[0]*8),int(v->pos[1]*8),16*8) &&
				      (v->status==STATUS_PLAYER || fabsf(v->speedFwd)>=.04f || bayPosition(g,*v)!=Inside ||
				       g.contains(x,y,int(player::g.z*8)));
			}
		}
		const bool service=bays.visit==i && bays.repairing>=0;
		raise=active && raise && !service;
		const bool obstructed=!raise && g.lift && blocked(g);
		if (service && obstructed) bays.cancel();
		if (g.advance(raise,obstructed,ticks)) bays.doors|=uint64_t(1)<<i;
		if (g.lift>=g.Travel*3/4) bays.clear|=uint64_t(1)<<i;
		if (slot>=0 && (home || bays.live[slot])) hideout(bays,g,slot,home);
		if (branch && near && active && g.door!=g.Closed && car && car->status==STATUS_PLAYER &&
		    g.contains(int(car->pos[0]*8),int(car->pos[1]*8),int(car->pos[2]*8))) inside=i;
	}
	if (s_departed!=inside) s_departed=-1;
	if (inside>=0 && (car->health<250 || player::vehicleTransition() || !scm_host::host().playerControlOn()))
		inside=-1;
	if (s_shop.active() && (inside!=s_shop.bay || driver!=s_shop.car || player::g.health<=0 ||
	    scm_host::vm().activePanel() || player::isBusted())) closeWorkshop();
	if (inside>=0 && player::g.health>0 && !player::isBusted() && !scm_host::vm().activePanel()) {
		const auto& g=bays.entries[inside];
		visitWorkshop(inside,g,g.workshop(),*car,driver);
	}
}

void update() {
	vehmdl::update();
	vehmdl::streamTuning(scm_host::vm().requestedMods());
	static uint32_t s_lastVbl;
	const uint32_t vb = timing::vblanks();
	const int ticks = scm_host::vm().presentation().scaled(scm::Presentation::Vehicles,
		vb - s_lastVbl > 6 ? 6 : vb - s_lastVbl);
	const auto& policy=scm_host::rules();
	const bool outside=policy.streaming && !world::area() && player::g.health>0 &&
	                   !player::isBusted() && !cutscene::active();
	response.update(ticks,outside && policy.pursuit(player::g.wantedLevel),
	                policy.pursuitHeli(player::g.wantedLevel));
	if (!outside || !policy.traffic.emergency) response.ready(0);
	++s_trafficFrame;
	if (world::area()) s_signalCount=0;
	else if ((s_trafficFrame&15)==1)
		s_signalCount=world::roadLights(s_signals,24,player::g.x,player::g.y,player::g.z);
	if (scm_host::rules().streaming) {
		if (s_trafficFrame%12==0) serviceRoadblocks();
		if (outside && s_trafficFrame%15==0) emergencyDispatch();
		spawnRandomTrain();
		const bool first = s_trafficFrame == 1;
		const bool civilian = scm_host::rules().trafficDue(s_trafficPhase) || first;
		const bool patrol = first || s_trafficFrame % 24 == 0;
		if (civilian || patrol) spawnTraffic(civilian, patrol);
	}
	const float frameMs = (float)ticks * (1000.0f / 60.0f) * (float)dbg::opts.simSpeedQ / 4.0f;
	s_lastVbl = vb;
	updateGarages(ticks);
	// SCM runs before veh::update, so a respray is visible for one VM tick.
	for (auto& car : g_cars) car.v.resprayed = false;
	auto& garages = scm_host::garages();
	const int id = player::driving() ? player::vehicleId() : -1;
	auto* car = get(id);
	if (!car || car->status != STATUS_PLAYER || world::area() || cutscene::active()) garages.leave();
	else {
		using Bays = scm::Garages;
		const bool eligible = (car->cls == CLS_AUTOMOBILE || car->cls == CLS_BIKE) &&
		                      car->type != vehdata::VEH_BMX && !isRemote(car->modelId) &&
		                      !scm::TrafficRules::emergencyModel(car->modelId) &&
		                      !scm::TrafficRules::policeModel(car->modelId);
		const bool needed = car->health < 1000.f || car->burst || car->mods.engineBroken || player::g.wantedLevel > 0;
		int fee = garages.quote(id, scm_host::host().getPlayerCarHandle(), car->pos, player::g.money,
		                              eligible, needed, fabsf(car->speedFwd) < .04f);
		if (fee<0) garages.cancel();
		else {
			auto& g=garages.entries[garages.visit];
			if (bayPosition(g,*car)!=Inside) {
				garages.cancel();
				fee=Bays::Stop;
			} else if (garages.repairing!=id) {
				garages.cancel();
				if (g.lift==g.Travel && !blocked(g)) {
					garages.repairing=id;
					holdPosition(id);
				}
				fee=Bays::Unavailable;
			} else if (g.lift || (garages.delay+=ticks)<60) fee=Bays::Unavailable;
		}
		if (fee != garages.lastResult && fee != Bays::Unavailable && fee < 0) {
			const char* text = fee == Bays::Poor ? "YOU NEED $100" : fee == Bays::Stop ? "STOP INSIDE" :
			                   fee == Bays::Clean ? "NO REPAIRS NEEDED" : "VEHICLE REFUSED";
			chud::showBanner(chud::BANNER_MISSION_PASSED, "PAY 'N' SPRAY", text, 0, 0, 90);
			if (fee == Bays::Poor || fee == Bays::Rejected) sfx::error();
		}
		garages.lastResult = fee;
		if (fee >= 0) {
			garages.cancel();
			garages.serviced=id;
			repair(id);
			if (!car->keepColour) {
				const auto& info = g_cars[id].h;
				const int n = info.numColours > 8 ? 8 : info.numColours;
				for (int i = 0; i < n; ++i) {
					const auto* pair = info.colours[(s_trafficFrame + i) % n];
					if (pair[0] == car->colPrim && pair[1] == car->colSec) continue;
					car->colPrim = pair[0];
					car->colSec = pair[1];
					break;
				}
			}
			player::g.money -= fee;
			if (player::g.wantedLevel) player::suspendWanted();
			car->resprayed = true;
			sfx::select_();
			chud::showBanner(chud::BANNER_MISSION_PASSED, "PAY 'N' SPRAY", fee ? "REPAIRED - $100" : "FREE REPAIR", 0, 0, 150);
		}
	}
	skid::update();
	uint16_t active = 0, traffic = 0;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE) continue;
		if (c.responseTicks && (!v.npcDriver || v.scriptOwned || v.playerOwned || v.status==STATUS_WRECKED)) finishCall(c);
		if (v.npcDriver && ((i+s_trafficFrame)&3)==0) c.yieldSide=yieldSide(c);
		if (c.roadblock && (c.blockGeneration!=scm_host::rules().roadblocks.generation ||
		    (c.roadblock==PatrolBarrier && !roadPursuit()))) {
			c.roadblock=0;
			if (!v.playerOwned && !v.scriptOwned && player::vehicleId()!=i) { remove(i); continue; }
		}
		const bool seen = peds::visible(v.pos[0], v.pos[1], v.pos[2] + 1.0f, 3.5f);
		if (v.npcDriver && seen) { c.trafficSeen = true; c.trafficOffscreen = 0; }
		else if (v.npcDriver && c.trafficOffscreen < 600) c.trafficOffscreen++;
		if (!c.locomotive && !v.linked && !v.scriptFlight && v.status != STATUS_PLAYER && !v.playerOwned && !v.scriptOwned &&
		    !seen && !vigilante::target(i)) {
			const float dx = v.pos[0] - player::g.x, dy = v.pos[1] - player::g.y;
			if ((v.npcDriver && !c.responseTicks && ((c.trafficSeen && c.trafficOffscreen > 120 &&
			                      dx * dx + dy * dy > 48.0f * 48.0f) ||
			                     (!c.trafficSeen && !c.pieceTicks && s_trafficFrame - c.trafficBorn > 180 &&
			                      dx * dx + dy * dy > 22.0f * 22.0f))) ||
			    dx * dx + dy * dy > ((v.npcDriver || c.ambientTrain) ? 80.0f * 80.0f : 45.0f * 45.0f)) { remove(i); continue; }
		}
		active++;
		traffic += v.npcDriver;
		if (v.collisionLoad.frames) v.collisionLoad.tick(collisionPending(v));
		if (!v.inArea(0)) continue;
		if (!c.placed) {
			const Model* m = vehmdl::get(v.model);
			if (!m || m->state == STATE_FAILED) { hud::log("\x1b[33mveh #%d: model failed\x1b[39m", i); remove(i); continue; }
			// placed once the ground under it is resident: waiting for the
			// whole collision / sector window to go idle left a spawn hanging
			// (invisible, not enterable) for as long as anything streamed
			// Distant traffic already has a road height and follows its route kinematically.
			const bool bypass = v.collisionLoad.mode != scm::CollisionLoad::Normal && !v.collisionLoad.frames;
			if (!v.collisionLoad.frames && m->state == STATE_READY && ((v.cls==CLS_TRAIN && c.track>=0) || bypass || v.frozen || v.exactPlacement || v.noCollision || v.playback || v.linked || v.scriptFlight || ((v.npcDriver || v.scriptDriver) && !inRange(v)) || !col::nearPending() ||
			    groundReady(v) || (++c.placeWait > 240 && !inRange(v))))
				setupFromModel(c);
			continue;
		}
		if (c.roadblock && !c.crewDeployed && !v.playerOwned && !v.scriptOwned &&
		    v.status==STATUS_PHYSICS && (s_trafficFrame+i)%20==0) c.crewDeployed=deployCrew(c);
		if (v.status == STATUS_WRECKED && c.wreckBurn > 0.0f) c.wreckBurn -= frameMs;
		// Loose hinges move with travel and gravity. A closing door catches its latch.
		if (v.freeDoors && !v.held()) {
			for (int d=0;d<NUM_DOORS;++d) {
				if (!(v.freeDoors & (1u<<d))) continue;
				const float tilt=d<4 ? v.right[2]*((d==DOOR_LF || d==DOOR_LR) ? 1.f : -1.f) : -v.up[2]*.15f;
				const float motion=d==DOOR_BONNET ? v.speedFwd : -v.speedFwd;
				const float delta=clampf((tilt+motion)*.08f,-.035f,.035f);
				if (fabsf(delta)>.0001f) setDoor(i,d,v.door[d]+delta*ticks);
			}
		}
		// CAutomobile::ProcessCarOnFireAndExplode (per frame: a parked car sleeps)
		const bool burning = v.status != STATUS_WRECKED && onFire(i);
		if (burning) {
			v.burnTimer += frameMs;
			if (v.npcDriver && !v.scriptOwned && !c.cutscene && v.burnTimer>=450.f &&
			    (v.cls==CLS_AUTOMOBILE || v.cls==CLS_BIKE)) {
				ejectDriver(i,false);
				v.engineOn=v.siren=false;
				v.handbrake=c.pad.handbrake=true;
			}
			if (v.burnTimer >= vehicle_action::FuseSeconds*1000.f) {
				blowUp(i);
				continue;
			}
		}
		if (!burning) v.burnTimer = 0;
		if (v.status == STATUS_WRECKED) c.alarmTicks = 0;
		if (c.alarmTicks > 0) c.alarmTicks = c.alarmTicks > ticks ? c.alarmTicks - ticks : 0;
		if (!audio::enabled()) continue;
		const Gear& g = c.gears[c.gear];
		const float gd = fx::toFloat(g.down), gm = fx::toFloat(g.maxVel);
		aeveh::Params p;
		p.x = v.pos[0]; p.y = v.pos[1]; p.z = v.pos[2];
		p.speed = v.cls == CLS_HELI || v.cls == CLS_PLANE ? v.rotor * c.h.maxVelocity : v.speedFwd;
		p.maxVelocity = c.h.maxVelocity;
		p.revs = v.cls == CLS_HELI || v.cls == CLS_PLANE ? v.rotor
		         : v.gear ? clampf((fabsf(v.speedFwd) - gd) / (gm - gd + 1e-4f), 0.0f, 1.0f) : 0.0f;
		p.gas = v.cls == CLS_HELI || v.cls == CLS_PLANE ? clampf(c.pad.accel - c.pad.brake, -1.0f, 1.0f) * (v.engineOn ? 1.0f : 0.0f) : v.gas;
		p.gear = v.gear;
		p.numGears = c.h.numGears;
		p.engineOn = v.engineOn && v.type != vehdata::VEH_BMX &&
		             !(v.cls == CLS_HELI && (v.muteHeli || scm_host::rules().muteHelis));
		p.player = v.status == STATUS_PLAYER;
		p.wrecked = v.status == STATUS_WRECKED;
		const bool alarm = c.alarmTicks > 0 && (c.alarmTicks % 60) >= 30;
		const bool canSignal = v.cls != CLS_HELI && v.cls != CLS_PLANE;
		const bool impatient=v.npcDriver && !v.scriptOwned && !sounding(c) && !c.responseTicks &&
		                     !v.hidden && v.status==STATUS_PHYSICS && c.queue.horn(v.drivingStyle);
		p.horn = canSignal && (v.horn || alarm || impatient);
		p.siren = canSignal && sounding(c);
		p.onFire = burning || (v.status == STATUS_WRECKED && c.wreckBurn > 0.0f);
		p.skid = v.skid;
		p.surface = c.surf[WHEEL_RL];
		aeveh::update(v.audio, p);
	}
	for (Fx& f : s_fx)
		if (f.used && (f.t += frameMs / 1000.0f) > 3.0f) f.used = false;
	s_stats.active = active;
	s_stats.traffic = traffic;
	s_stats.skids = (uint16_t)skid::active();
}

// Intersect the vertical line above the feet with the oriented body.
bool underCar(float x,float y,float z) {
	const float point[]={x,y,z};
	for (const auto& c:g_cars) {
		const auto& v=c.v;
		if (v.status==STATUS_FREE || !c.placed || v.hidden || v.noCollision ||
		    !v.inArea(world::area()) || (v.cls!=CLS_AUTOMOBILE && v.cls!=CLS_BIKE)) continue;
		const auto* m=vehmdl::get(v.model);
		if (!m || fabsf(v.pos[2]-z)>2.5f || z>=v.pos[2]) continue;
		float local[3];
		toLocal(v,point,local);
		const float up[]={v.right[2],v.fwd[2],v.up[2]};
		if (contacts::trapped(local,up,m->bmin,m->bmax)) return true;
	}
	return false;
}

// pedVehicleCandidate uses these contiguous blocks in pushPed.
static_assert(offsetof(Vehicle, right) == offsetof(Vehicle, pos) + 12 &&
              offsetof(Vehicle, fwd) == offsetof(Vehicle, pos) + 24 &&
              offsetof(Model, bmax) == offsetof(Model, bmin) + 12);

bool touchesPed(int id, float x, float y, float footZ, bool prone) {
	const auto* v=get(id);
	if (!v || v->noCollision || !v->inArea(world::area()) || !g_cars[id].placed) return false;
	const auto* m=vehmdl::get(v->model);
	if (!m) return false;
	const float foot[]={x,y,footZ};
	float axes[3][3], box[6];
	memcpy(axes[0],v->right,sizeof axes[0]);
	memcpy(axes[1],v->fwd,sizeof axes[1]);
	memcpy(axes[2],v->up,sizeof axes[2]);
	memcpy(box,m->bmin,sizeof m->bmin);
	memcpy(box+3,m->bmax,sizeof m->bmax);
	return contacts::capsuleBox(foot,prone,v->pos,axes,box,col::PED_RADIUS+.01f);
}

bool pushPed(float& x, float& y, float z, float r, int skip, PedHit* hit, int body) {
	bool touched = false;
	if (hit) hit->id = -1;
	for (int i = 0; i < MAX; i++) {
		Car& c = g_cars[i];
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.inArea(world::area()) || !c.placed || v.noCollision || i == skip) continue;
		const Model* m = vehmdl::get(v.model);
		if (!m) continue;
		const float w[3] = { x, y, z };
		if (!pedVehicleCandidate(v.pos, m->bmin, w, r)) continue;
		float l[3];
		toLocal(v, w, l);
		if (l[2] < m->bmin[2] - 0.3f || l[2] > m->bmax[2] + 0.2f) continue;
		const float x0 = m->bmin[0] - r, x1 = m->bmax[0] + r, y0 = m->bmin[1] - r, y1 = m->bmax[1] + r;
		if (l[0] <= x0 || l[0] >= x1 || l[1] <= y0 || l[1] >= y1) continue;
		contacts::recent.record(body,contacts::car(i));
		const float px[4] = { x0 - l[0], x1 - l[0], y0 - l[1], y1 - l[1] };
		int best = 0;
		for (int k = 1; k < 4; k++)
			if (fabsf(px[k]) < fabsf(px[best])) best = k;
		const float d[3] = { best < 2 ? px[best] : 0.0f, best >= 2 ? px[best] : 0.0f, 0.0f };
		float dw[3];
		dirToWorld(v, d, dw);
		x += dw[0];
		y += dw[1];
		touched = true;
		const float spd = len(v.moveSpeed);
		if (hit && spd > (hit->id < 0 ? 0.0f : hit->speed)) *hit = { i, v.moveSpeed[0], v.moveSpeed[1], spd };
	}
	return touched;
}

void pedHitSound(int id, float x, float y, float z) {
	if (const Vehicle* v = get(id)) aeveh::event(v->audio, aeveh::EV_PED_HIT, x, y, z);
}

// ---- drawing ------------------------------------------------------------------------
static inline void mult4x3(const s32* m) {
	gx::gxMultiply43(&MATRIX_MULT4x3, m);
}

static_assert(offsetof(Vehicle, fwd) == offsetof(Vehicle, right) + 12 &&
              offsetof(Vehicle, up) == offsetof(Vehicle, right) + 24);
static_assert(offsetof(View, originX) == 0 && offsetof(View, originY) == 4 && offsetof(View, originZ) == 8);
extern "C" void gxVehicleBody(volatile s32*, const float*, const float*, const View*);
extern "C" void gxVehicleWheel(volatile s32*, uint32_t, uint32_t, int32_t, const s32*);

static uint32_t wheelSinCos(float angle) {
	const int phase = (int)(angle * 5215.19f) & 0x7FFF;
	return uint16_t(sinLerp(phase)) | (uint32_t(uint16_t(cosLerp(phase))) << 16);
}

static void callPart(const Model& m, const Part& p) {
	if (m.scaleExp) {
		MATRIX_CONTROL = GL_POSITION;   // scale the positions only, normals stay unit
		const s32 s = 4096 << m.scaleExp;
		MATRIX_SCALE = s; MATRIX_SCALE = s; MATRIX_SCALE = s;
		MATRIX_CONTROL = GL_MODELVIEW;
	}
	gx::callList(p.list);
}

static_assert(sizeof(Part) == 112 && offsetof(Part, comp) == 6 && offsetof(Part, variant) == 7 &&
              offsetof(Part, vis) == 11 && offsetof(Part, extra) == 12 && MAX_PARTS <= 255);
static_assert(COMP_WHEEL == 2 && COMP_COUNT <= 32 && DMG_OK == 0 && DMG_DAMAGED == 1 && DMG_MISSING == 2 &&
              VAR_ANY == 0 && VAR_OK == 1 && VAR_DAM == 2);
extern "C" unsigned gxVehicleParts(const Part*, unsigned, unsigned, const uint8_t*, uint32_t, uint8_t*);

// rotation about a model axis (0 x, 1 y, 2 z), angle in radians
static void rotAxis(int axis, float a) {
	if (a == 0.0f) return;
	const s16 ang = (s16)((int)(a * 5215.19f) & 0x7FFF);
	const s32 s = sinLerp(ang), co = cosLerp(ang);
	gx::gxAxisRotation(&MATRIX_MULT3x3, axis, s, co);
}

static void animRot(const Car& c, uint8_t anim) {
	const Vehicle& v = c.v;
	const float rotor = fx::toFloat(c.rotorAngle);
	switch (anim) {
	case ANIM_MOVABLE: {
		const float t=v.componentOffset;
		if (!t) break;
		if (v.modelId==530) glTranslatef32(0,0,(int)(t*8192.f));
		else rotAxis(0,t*(v.modelId==406 ? 1.f : v.modelId==592 ? -1.2f : .55f));
		break;
	}
	case ANIM_STEER: rotAxis(2, v.steer); break;
	case ANIM_WHEEL_F: rotAxis(0, -fx::toFloat(c.wheelRot[WHEEL_FL])); break;
	case ANIM_WHEEL_R: rotAxis(0, -fx::toFloat(c.wheelRot[WHEEL_RL])); break;
	case ANIM_ROTOR: rotAxis(2, rotor); break;
	case ANIM_ROTOR2: rotAxis(0, rotor * 2.0f); break;
	case ANIM_PROP: rotAxis(1, rotor * 1.5f); break;
	case ANIM_RUDDER: rotAxis(2, -v.yawIn * 0.4f); break;
	case ANIM_ELEVATOR: rotAxis(0, v.pitchIn * 0.35f); break;
	case ANIM_AILERON_L: rotAxis(0, v.rollIn * 0.35f); break;
	case ANIM_AILERON_R: rotAxis(0, -v.rollIn * 0.35f); break;
	default: break;
	}
}

static u32 vehiclePoly(const Vehicle& v) {
	const unsigned alpha=(v.scriptAlpha*31u+254)/255;
	return POLY_ALPHA(alpha) | POLY_CULL_NONE | POLY_FOG | (alpha<31 ? POLY_ID(3) : 0);
}

// The DS pack omits *_vlo. Build a small silhouette from the handling bounds
// and wheel dummies so distant cars don't exhaust polygon RAM before the map.
// Tint paint channels only. Shared model textures, glass and lamps stay intact.
static void paintColour(const Vehicle& v,uint8_t index,u8& r,u8& g,u8& b) {
	vehdata::colour(index,r,g,b);
	if (!v.dirt) return;
	const int t=v.dirt;
	r+=(int(106-r)*t)>>5;
	g+=(int(91-g)*t)>>5;
	b+=(int(70-b)*t)>>5;
}

static int drawTrafficLod(const Car& c, const View& w) {
	const Vehicle& v = c.v;
	const Model& m = *vehmdl::get(v.model);
	MATRIX_RESTORE = VIEW_SLOT;
	gxVehicleBody(&MATRIX_MULT4x3, v.right, v.pos, &w);
	GFX_TEX_FORMAT = 0;
	glPolyFmt(vehiclePoly(v));
	u8 r, g, b;
	paintColour(v,v.colPrim, r, g, b);
	const u16 paint = RGB15(r >> 3, g >> 3, b >> 3);
	const u16 side = RGB15((r * 3) >> 5, (g * 3) >> 5, (b * 3) >> 5);
	const int width = (c.bmax.x - c.bmin.x) / 2;
	const int rear = c.bmin.y, nose = c.bmax.y, length = nose - rear;
	const int floor = c.bmin.z, roof = c.bmax.z, belt = floor + (roof - floor) * 5 / 9;
	const int back = rear + length / 6, front = nose - length / 4;
	const int top = width * 4 / 5;
	const int inset = length / 10;
	auto vertex = [](int x, int y, int z) {
		constexpr int shift = fx::SH - 12;
		glVertex3v16(x >> shift, y >> shift, z >> shift);
	};
	glBegin(GL_QUADS);
	for (int sign : {-1, 1}) {
		const int x = sign * width, y = sign < 0 ? rear : nose;
		const int glass = sign < 0 ? back : front;
		glColor(side);
		vertex(x, rear, floor); vertex(x, nose, floor); vertex(x, nose, belt); vertex(x, rear, belt);
		vertex(-width, y, floor); vertex(width, y, floor); vertex(width, y, belt); vertex(-width, y, belt);
		glColor(RGB15(5, 7, 9));
		vertex(x, back, belt); vertex(x, front, belt);
		vertex(sign * top, front - inset, roof); vertex(sign * top, back + inset, roof);
		glColor(RGB15(8, 11, 14));
		vertex(-width, glass, belt); vertex(width, glass, belt);
		vertex(top, glass - sign * inset, roof); vertex(-top, glass - sign * inset, roof);
		glColor(paint);
		vertex(-width, y, belt); vertex(width, y, belt); vertex(width, glass, belt); vertex(-width, glass, belt);
	}
	glColor(paint);
	vertex(-top, back + inset, roof); vertex(top, back + inset, roof);
	vertex(top, front - inset, roof); vertex(-top, front - inset, roof);
	glColor(RGB15(2, 2, 2));
	for (int i = 0; i < 4; ++i) {
		const int x = m.wheelPos[i][0] < 0 ? -width - fx::F(0.02) : width + fx::F(0.02);
		const int y = fx::fromFloat(m.wheelPos[i][1]);
		const int z = fx::fromFloat(m.wheelPos[i][2]) + c.k.suspLower;
		const int rad = c.wheelR[i == WHEEL_FL || i == WHEEL_FR ? 0 : 1];
		vertex(x, y - rad, z - rad); vertex(x, y + rad, z - rad);
		vertex(x, y + rad, z + rad); vertex(x, y - rad, z + rad);
	}
	glEnd();
	return 15;
}

// Compact spoiler on the rear deck. Uses the body matrix and local bounds.
// CVehicle::AddVehicleUpgrade. Shared lists use car-local attachment points.
// Reserve space for the chassis and the wheels before drawing optional parts.
static int drawUpgrades(const Vehicle& v,const Model& m,const View& w,unsigned& replace,const Upgrade*& wheels) {
	if (v.status==STATUS_WRECKED || v.scriptAlpha!=255) return 0;
	const float x=w.eyeX-v.pos[0], y=w.eyeY-v.pos[1];
	if (x*x+y*y>24.f*24.f) return 0;
	int polys,verts;
	glGetInt(GL_GET_POLYGON_RAM_COUNT,&polys);
	glGetInt(GL_GET_VERTEX_RAM_COUNT,&verts);
	int room=2048-polys;
	if ((6144-verts)/3<room) room=(6144-verts)/3;
	for (int i=0;i<m.numParts;++i) if (i!=m.wheelPart && m.parts[i].variant!=VAR_DAM) room-=m.parts[i].tris;
	if (m.wheelPart>=0) {
		const auto* mesh=upgrade(v.mods.fitted[12]);
		if (mesh && mesh->radius && room>=4*mesh->tris) wheels=mesh;
		room-=4*(wheels ? wheels->tris : m.parts[m.wheelPart].tris);
	}
	int drawn=0;
	for (int slot=0;slot<17;++slot) {
		int part=v.mods.fitted[slot];
		if (!part || slot==9 || slot==10 || slot==12) continue;
		const int pair=scm::pairedPart(part);
		const auto* a=upgrade(part);
		const auto* b=upgrade(pair);
		if (!a || (pair && !b) || a->tris+(b ? b->tris : 0)>room) continue;
		const int comp=slot==14 ? COMP_BUMP_FRONT : slot==15 ? COMP_BUMP_REAR :
		               slot==2 ? COMP_BOOT : slot<2 ? COMP_BONNET : COMP_NONE;
		if (comp!=COMP_NONE && v.dmg[comp]==DMG_MISSING) continue;
		for (int i=0;i<(pair ? 2 : 1);++i) {
			const char* name=scm::partName(i ? pair : part);
			const auto* mesh=i ? b : a;
			int mount=slot;
			if (slot==1 && name[3]=='r') mount=9;
			if (slot==3 && name[3]=='r') mount=10;
			if (slot==14 || slot==15) mount=slot-3;
			MATRIX_RESTORE=BODY_SLOT;
			// Exhaust and miscellaneous meshes already have chassis coordinates.
			if (mount<13 && (m.mountsPresent & (1u<<mount))) {
				const auto* p=m.mounts[mount];
				glTranslatef32(p[0]*16,p[1]*16,p[2]*16);
			}
			gx::callList(mesh->list);
			drawn+=mesh->tris;
			room-=mesh->tris;
		}
		if (slot==14 || slot==15) replace|=1u<<comp;
	}
	return drawn;
}

static int drawCar(Car& c, const View& w) {
	Vehicle& v = c.v;
	Model& m = *vehmdl::get(v.model);
	m.lastUse = timing::vblanks();
	u8 r, g, b;
	paintColour(v,v.colPrim, r, g, b);
	const u16 prim = RGB15(r >> 3, g >> 3, b >> 3);
	paintColour(v,v.colSec, r, g, b);
	const u16 sec = RGB15(r >> 3, g >> 3, b >> 3);
	u16 third=0, fourth=0;
	if (m.extraPaint) {
		paintColour(v,v.mods.colour3,r,g,b);
		third=RGB15(r>>3,g>>3,b>>3);
		paintColour(v,v.mods.colour4,r,g,b);
		fourth=RGB15(r>>3,g>>3,b>>3);
	}
	vehmdl::applyPaint(m,v.paintApplied ? v.paintIndex : -1);
	vehmdl::setColours(m,m.currentRemap ? 0x7fff : prim,sec,v.lights,third,fourth);
	if (v.scriptAlpha<255) vehmdl::setOpacity(m,v.scriptAlpha);
	MATRIX_RESTORE = VIEW_SLOT;
	gxVehicleBody(&MATRIX_MULT4x3, v.right, v.pos, &w);
	if (v.cls == CLS_BIKE && v.lean != 0.0f) {
		// lean about the ground line: T(0, 0, zg) Ry(lean) T(0, 0, -zg)
		const float zg = leanPivot(c), s = sinf(v.lean), co = cosf(v.lean);
		const s32 L[12] = { (s32)(co * 4096.0f), 0, (s32)(-s * 4096.0f), 0, 4096, 0, (s32)(s * 4096.0f), 0, (s32)(co * 4096.0f),
		                    (s32)(-zg * s * 4096.0f), 0, (s32)((zg - zg * co) * 4096.0f) };
		mult4x3(L);
	}
	glStoreMatrix(BODY_SLOT);
	int tris = 0;
	unsigned replace=0;
	const Upgrade* wheels=nullptr;
	for (auto part:v.mods.fitted) if (part) {
		tris+=drawUpgrades(v,m,w,replace,wheels);
		break;
	}
	uint8_t visible[MAX_PARTS];
	const unsigned hidden = v.rotor < 0.6f ? VIS_FAST : VIS_SLOW;
	const unsigned count = gxVehicleParts(m.parts, m.numParts, v.extras | (hidden << 8), v.dmg, c.hasDam, visible);
	for (unsigned i = 0; i < count; ++i) {
		const Part& p = m.parts[visible[i]];
		if (replace & (1u<<p.comp)) continue;
		if (p.vis==VIS_GEAR && v.gearTravel==Vehicle::gearTicks) continue;
		MATRIX_RESTORE = BODY_SLOT;
		if (p.vis==VIS_GEAR && v.gearTravel) glTranslatef32(0,0,int(v.retraction()*4096));
		if (p.hinge >= 0) {
			mult4x3(m.hingeM[p.comp]);
			if (p.comp >= COMP_DOOR_LF && p.comp <= COMP_DOOR_RR) {
				const int d = p.comp - COMP_DOOR_LF;
				rotAxis(2, v.door[d] * DOOR_OPEN_ANGLE * (d == DOOR_LF || d == DOOR_LR ? -1.0f : 1.0f));
			} else if (p.comp == COMP_BONNET || p.comp == COMP_BOOT) {
				const bool hood = p.comp == COMP_BONNET;
				rotAxis(0, v.door[hood ? DOOR_BONNET : DOOR_BOOT] * (hood ? 1.f : -1.f));
			}
		} else if (p.anim1) {
			mult4x3(m.animM[p.m1]);
			animRot(c, p.anim1);
			if (p.anim2) {
				mult4x3(m.animM[p.m2]);
				animRot(c, p.anim2);
			}
		}
		if (!p.identity) mult4x3(p.below);
		callPart(m, p);
		tris += p.tris;
	}
	// car wheels: spin about x, steer about z, left side turned round (hubcap out)
	if (m.wheelPart >= 0 && !m.bikeWheels && v.gearTravel<Vehicle::gearTicks) {
		const Part& p = m.parts[m.wheelPart];
		for (int i = 0; i < 4; i++) {
			const bool front = i == WHEEL_FL || i == WHEEL_FR, left = i == WHEEL_FL || i == WHEEL_RL;
			const int32_t sc = wheels ? int32_t(m.wheelRadius[front ? 0 : 1]*(4096.f*16777216.f)/wheels->radius)
			                          : m.wheelScaleQ24[front ? 0 : 1];
			const float wr = fx::toFloat(c.wheelRot[i]);
			const float spin = left ? wr : -wr;
			const float st = (front ? v.steer : 0.0f) + (left ? 3.14159265f : 0.0f);
			const float rad = m.wheelRadius[front ? 0 : 1];
			const float lift=v.cls==CLS_AUTOMOBILE ? c.lift[i]*(1.f/1024) : 0.f;
			const float lz = fx::toFloat(c.lineStart[i].z), ll = fx::toFloat(c.lineLen[i])+lift;
			float z = c.cutscene ? m.wheelPos[i][2] : m.wheelPos[i][2] + fx::toFloat(c.k.suspLower)-lift;
			if (!c.cutscene && c.frac[i] < fx::ONE) z = lz - fx::toFloat(c.frac[i]) * ll + rad;
			if (v.gearTravel) z+=v.retraction()*(rad*2.f+.45f);
			const bool burst = v.burst & (1u << i);
			const s32 translation[3] = {
				(s32)(m.wheelPos[i][0] * 4096.0f),
				(s32)(m.wheelPos[i][1] * 4096.0f),
				(s32)((z - (burst ? rad * 0.25f : 0.0f)) * 4096.0f)
			};
			const uint32_t spinPair = wheelSinCos(spin), steerPair = wheelSinCos(st);
			MATRIX_RESTORE = BODY_SLOT;
			gxVehicleWheel(&MATRIX_MULT4x3, spinPair, steerPair, burst ? -sc : sc, translation);
			if (wheels) { gx::callList(wheels->list); tris+=wheels->tris; }
			else { callPart(m,p); tris+=p.tris; }
		}
	}
	if (v.scriptAlpha<255) vehmdl::setOpacity(m,255);
	return tris;
}

// camera-facing sprite at SA point p (size m), glow / puff textures
struct Billboard {
	bool ready = false;
	v16 corner[4][3];
};

static void sprite(Billboard& billboard, const View& w, const float p[3], float size, u16 col, int alpha,
                   const tex::Texture* t, int id) {
	if (!t || alpha <= 0) return;
	static const s8 k[4][2] = { { -1, -1 }, { 1, -1 }, { 1, 1 }, { -1, 1 } };
	if (!billboard.ready) {
		const float sy = sinf(w.yaw), cy = cosf(w.yaw), sp = sinf(w.pitch), cp = cosf(w.pitch);
		const float R[3] = { cy, 0.0f, -sy }, U[3] = { -sp * sy, cp, -sp * cy };
		for (int i = 0; i < 4; ++i)
			for (int axis = 0; axis < 3; ++axis)
				billboard.corner[i][axis] = floattov16(R[axis] * k[i][0] + U[axis] * k[i][1]);
		billboard.ready = true;
	}
	glPushMatrix();
	glTranslatef(p[0] - w.originX, p[2] - w.originZ, -(p[1] - w.originY));
	glScalef(size, size, size);
	glPolyFmt(POLY_ALPHA(alpha > 31 ? 31 : alpha) | POLY_CULL_NONE | POLY_ID(id & 63) | POLY_FOG);
	glBindTexture(GL_TEXTURE_2D, t->id);
	glColor(col);
	const t16 tw = inttot16(t->w), th = inttot16(t->h);
	glBegin(GL_QUADS);
	gxSpriteQuad(&GFX_TEX_COORD, billboard.corner, tw, th);
	glEnd();
	glPopMatrix(1);
}

// Mirrored lamps share all nine products. Keep the addition order of
// toWorld so the two sprite positions round exactly as independent calls.
static void lampPair(const Vehicle& v, const float local[3], float a[3], float b[3]) {
	for (int k = 0; k < 3; ++k) {
		const float x = local[0] * v.right[k], y = local[1] * v.fwd[k], z = local[2] * v.up[k];
		a[k] = v.pos[k] + x + y + z;
		b[k] = v.pos[k] - x + y + z;
	}
}

// CVehicle::DoHeadLightBeam / CShadows::StoreCarLightShadow: the pool of light
// on the road ahead, a flat glow quad at the front wheels' contact height
static void headlightPool(const Car& c, const View& w, const tex::Texture* t, int id) {
	const Vehicle& v = c.v;
	const Model* m = vehmdl::get(v.model);
	if (!t || !m || v.up[2] < 0.7f || c.susp[WHEEL_FL] >= fx::ONE) return;
	const float gz = v.pos[2] + fx::toFloat(c.contactRel[WHEEL_FL].z) + 0.08f;
	const float reach = v.cls == CLS_BIKE ? 3.0f : 4.0f, half = v.cls == CLS_BIKE ? 1.1f : 1.7f;
	const float distance = m->bmax[1] + reach;
	const float ctr[] = {v.pos[0] + distance * v.fwd[0], v.pos[1] + distance * v.fwd[1]};
	const float f[2] = { v.fwd[0], v.fwd[1] }, rgt[2] = { v.right[0], v.right[1] };
	glPushMatrix();
	glTranslatef(ctr[0] - w.originX, gz - w.originZ, -(ctr[1] - w.originY));
	glScalef(4.0f, 4.0f, 4.0f);
	glPolyFmt(POLY_ALPHA(9) | POLY_CULL_NONE | POLY_ID(id & 63) | POLY_FOG);
	glBindTexture(GL_TEXTURE_2D, t->id);
	glColor(RGB15(31, 30, 24));
	const t16 tw = inttot16(t->w), th = inttot16(t->h);
	// Opposite corners are exact negatives. v16 conversion truncates toward zero.
	const float rx = rgt[0] * half, ry = rgt[1] * half;
	const float fx = f[0] * reach * 0.7f, fy = f[1] * reach * 0.7f;
	const v16 ax = floattov16((-rx - fx) * 0.25f), az = floattov16((ry + fy) * 0.25f);
	const v16 bx = floattov16((rx - fx) * 0.25f), bz = floattov16((fy - ry) * 0.25f);
	glBegin(GL_QUADS);
	gx::groundQuad(ax, az, bx, bz, tw, th);
	glEnd();
	glPopMatrix(1);
}

// Bicycles use engineOn for pedalling and share CLS_BIKE with motorcycles.
static inline bool hasLamps(const Vehicle& v) {
	return v.type != vehdata::VEH_BMX && v.status != STATUS_WRECKED;
}

void draw(const View& w) {
	if (world::area()) {
		bool any = false;
		for (auto& c : g_cars) if (c.v.status != STATUS_FREE && c.v.inArea(world::area())) { any=true; break; }
		if (!any) return;
	}
	const u32 t0 = timing::ticks();
	uint16_t drawn = 0, lights = 0;
	int tris = 0;
	// car light: the sun direction (moon / overhead at night) in the timecyc ped light colour
	const float* sun = timecycle::vectorToSun();
	float ld[3] = { -sun[0], -sun[2], sun[1] };   // SA -> GL, pointing away from the sun
	if (sun[2] < 0.2f) { ld[0] = 0.3f; ld[1] = -0.9f; ld[2] = 0.3f; }
	normalise(ld);
	u8 lr = 255, lg = 255, lb = 255;
	if (dbg::opts.pedLight) timecycle::pedLight(lr, lg, lb);
	const u16 light = RGB15(lr >> 3, lg >> 3, lb >> 3);
	glStoreMatrix(VIEW_SLOT);
	const v10 lx = floattov10(ld[0] * 0.98f), ly = floattov10(ld[1] * 0.98f), lz = floattov10(ld[2] * 0.98f);
	glLight(0, light, lx, ly, lz);
	bool wreckLight = false;
	const bool blackout = scm_host::rules().vehicleBlackout;
	const auto lighting = vehicle_environment::lighting(player::g_clockH, player::g_clockM, weather::g.foggyness, weather::g.wetRoads);
	const float fx_ = -sinf(w.yaw), fy_ = cosf(w.yaw);
	for (Car& c : g_cars) {
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.inArea(world::area()) || v.hidden || !v.scriptAlpha || !c.placed || !vehmdl::ready(v.model)) continue;
		v.lights = hasLamps(v) && v.lightControl.enabled(lighting.automatic(unsigned(&c - g_cars)), v.engineOn, blackout);
		const float dx = v.pos[0] - w.eyeX, dy = v.pos[1] - w.eyeY;
		if (dx * dx + dy * dy > (float)(dbg::opts.fogView * dbg::opts.fogView)) continue;
		// behind the camera (and not right next to it)
		const float rad = fx::toFloat(c.radius);
		const float front = dx * fx_ + dy * fy_;
		const float backPad = c.cutscene ? 1.5f : 6.0f;
		const float sidePad = c.cutscene ? 2.0f : 5.0f;
		if (front < -backPad - rad || fabsf(dx * fy_ - dy * fx_) > fmaxf(front, 0.0f) * 1.15f + rad + sidePad)
			continue;
		if (v.npcDriver && !c.cutscene && !v.scriptOwned &&
		    dx * dx + dy * dy > TRAFFIC_DETAIL_DIST * TRAFFIC_DETAIL_DIST) {
			tris += drawTrafficLod(c, w);
			drawn++;
			continue;
		}
		const bool wreck = v.status == STATUS_WRECKED;
		if (wreck != wreckLight) {
			wreckLight = wreck;
			MATRIX_RESTORE = VIEW_SLOT;
			glLight(0, wreck ? RGB15(5, 5, 5) : light, lx, ly, lz);
		}
		tris += drawCar(c, w);
		drawn++;
	}
	for (Debris& d : s_debris) {
		if (world::area() || !d.used || !vehmdl::ready(d.model)) continue;
		const Model& m = *vehmdl::get(d.model);
		const Part& p = m.parts[d.part];
		MATRIX_RESTORE = VIEW_SLOT;
		gxVehicleBody(&MATRIX_MULT4x3, d.r, d.pos, &w);
		if (p.hinge >= 0) mult4x3(m.hingeM[p.comp]);
		if (!p.identity) mult4x3(p.below);
		callPart(m, p);
	}
	MATRIX_RESTORE = VIEW_SLOT;
	GFX_TEX_FORMAT = 0;
	GFX_PAL_FORMAT = 0;
	glBindTexture(0, 0);
	if (!world::area()) skid::draw(w.originX, w.originY, w.originZ);
	MATRIX_RESTORE = VIEW_SLOT;
	if (!world::area()) water::draw(w.originX, w.originY, w.originZ, w.eyeX, w.eyeY);
	MATRIX_RESTORE = VIEW_SLOT;
	// fire on burning cars, smoke on damaged ones, explosion fireballs, lights
	const tex::Texture* glow = sky::glowTexture();
	const tex::Texture* puff = sky::puffTexture();
	Billboard billboard;
	int id = 40;
	const uint32_t now = timing::vblanks();
	if (!blackout && !world::area() && dbg::opts.vehLights) {
		const auto& p=player::g;
		const bool riots=riotTraffic(scm_host::rules().riots,p.x,p.y,p.z);
		int budget=8;
		for (int i=0;i<s_signalCount && budget;++i) {
			const auto& light=s_signals[i];
			if (!light.visible) continue;
			float pos[]={light.x*.125f,light.y*.125f,light.z*.125f};
			const float x=pos[0]-w.eyeX,y=pos[1]-w.eyeY;
			if (x*x+y*y>55.f*55.f || !peds::visible(pos[0],pos[1],pos[2],1.f)) continue;
			const auto phase=visiblePhase(now,light.eastWest,riots);
			if (phase==Light::Off) continue;
			pos[2]+=phase==Light::Green ? -.28f : phase==Light::Red ? .28f : 0.f;
			const u16 colour=phase==Light::Green ? RGB15(2,31,5) : phase==Light::Amber ? RGB15(31,20,0) : RGB15(31,2,1);
			sprite(billboard,w,pos,.38f,colour,31,glow,id++);
			--budget;
		}
	}
	for (Car& c : g_cars) {
		Vehicle& v = c.v;
		if (v.status == STATUS_FREE || !v.inArea(world::area()) || v.hidden || !v.scriptAlpha || !c.placed) continue;
		const Model* m = vehmdl::get(v.model);
		if (!m) continue;
		const float dx = v.pos[0] - w.eyeX, dy = v.pos[1] - w.eyeY;
		const bool near = dx * dx + dy * dy < 70.0f * 70.0f;
		// Ground contact shadow under vehicle (flat dark quad at wheel contact height)
		if (near && v.up[2] > 0.6f && v.cls != CLS_BOAT) {
			const float gz = c.susp[WHEEL_FL] < fx::ONE ? (v.pos[2] + fx::toFloat(c.contactRel[WHEEL_FL].z))
			                                            : (v.pos[2] + m->bmin[2]);
			const float hw = (m->bmax[0] - m->bmin[0]) * 0.58f;
			const float hl = (m->bmax[1] - m->bmin[1]) * 0.54f;
			weaponmodel::drawShadow(v.pos[0] - w.originX, gz - w.originZ, -(v.pos[1] - w.originY), hw, hl, heading(v));
		}
		if (v.mods.taxiLight && scm::CarMods::taxi(v.modelId) && near && !blackout &&
		    dbg::opts.vehLights && v.status!=STATUS_WRECKED) {
			const float roof[]={0.f,0.f,m->bmax[2]+.05f};
			float lamp[3];
			toWorld(v,roof,lamp);
			sprite(billboard,w,lamp,.48f,RGB15(31,25,7),28,glow,id++);
		}
		// Flashing emergency roof lightbar (police / SWAT / FBI / ambulance / firetruck)
		const bool emergency = v.siren || v.policePursuit || v.modelId == 596 || v.modelId == 597 || v.modelId == 598 ||
		                       v.modelId == 599 || v.modelId == 427 || v.modelId == 490 || v.modelId == 416 || v.modelId == 407;
		if (!blackout && near && emergency && v.status != STATUS_WRECKED && (v.horn || sounding(c))) {
			const bool phase = (now & 8) != 0;
			const float lL[3] = { -0.45f, 0.1f, m->bmax[2] + 0.12f };
			float wL[3], wR[3];
			lampPair(v, lL, wL, wR);
			sprite(billboard, w, wL, 0.55f, phase ? RGB15(31, 3, 3) : RGB15(4, 10, 31), 30, glow, id++);
			sprite(billboard, w, wR, 0.55f, phase ? RGB15(4, 10, 31) : RGB15(31, 3, 3), 30, glow, id++);
		}
		// CCoronas::RegisterCorona for the head / tail lights (+ NPC/player brake lights)
		const bool braking = v.brake > 0.1f || (v.npcDriver && c.pad.brake > 0.1f);
		if (dbg::opts.vehLights && near && (v.lights || (braking && !blackout && v.engineOn && hasLamps(v)))) {
			auto lamp = [&](const float* p, bool front, float size, u16 col, int a) {
				const bool pair = fabsf(p[0]) > 0.15f;
				const float local[3] = { p[0], p[1] + (front ? 0.05f : -0.05f), p[2] };
				float first[3], second[3];
				if (pair) lampPair(v, local, first, second);
				else toWorld(v, local, first);
				sprite(billboard, w, first, size, col, a, glow, id++);
				if (pair) sprite(billboard, w, second, size, col, a, glow, id++);
				lights += pair ? 2 : 1;
			};
			if (v.lights && m->hasHead) lamp(m->headlight, true, 0.55f, RGB15(31, 31, 26), 24);
			if (m->hasTail) lamp(m->taillight, false, braking ? 0.45f : 0.3f, RGB15(31, 4, 2), braking ? 28 : 18);
			if (v.lights && m->hasHead && v.cls != CLS_BOAT && v.cls != CLS_HELI && v.cls != CLS_PLANE) headlightPool(c, w, glow, id++);
		}
		if (!particles::enabled && !particles::flames) continue;
		const bool fire = onFire(int(&c-g_cars));
		if (!fire && (v.status==STATUS_WRECKED || v.health>=600.f)) continue;
		float e[3];
		const float el[3] = { m->engine[0], m->engine[1], m->bmax[2] * 0.6f };
		toWorld(v, el, e);
		if (particles::flames && fire) {
			for (int k = 0; k < 3; k++) {
				float q3[3] = { e[0], e[1], e[2] + 0.25f + 0.3f * k };
				const float flick = 0.45f + 0.15f * (float)((now * 7 + k * 13) % 5) / 4.0f;
				sprite(billboard, w, q3, flick * (v.status == STATUS_WRECKED ? 1.4f : 1.0f), RGB15(31, 18 - k * 5, 4), 26 - k * 5, glow, id++);
			}
		}
		if (particles::enabled) {
			const float t = (float)(now % 90) / 90.0f;
			float q3[3] = { e[0], e[1], e[2] + 0.6f + t * 2.0f };
			const int shade = fire ? 6 : v.health<400.f ? 16 : 23;
			const float density = fire ? 22.f : v.health<400.f ? 15.f : 7.f;
			sprite(billboard, w, q3, 0.5f + t * 0.8f, RGB15(shade, shade, shade), (int)(density * (1.0f - t)) + 2, puff, id++);
		}
	}
	for (Fx& f : s_fx) {
		if (!f.used) continue;
		const float t = f.t;
		if (particles::flames && t < 1.2f) {
			const float s = 1.0f + 3.5f * fminf(t / 0.35f, 1.0f);
			const int a = (int)(31.0f * (1.0f - t / 1.2f));
			sprite(billboard, w, f.pos, s, RGB15(31, 26, 10), a, glow, id++);
			const float q3[3] = { f.pos[0], f.pos[1], f.pos[2] + 0.8f };
			sprite(billboard, w, q3, s * 0.8f, RGB15(31, 12, 2), a, glow, id++);
		}
		if (!particles::enabled) continue;
		const float q3[3] = { f.pos[0], f.pos[1], f.pos[2] + 1.0f + t * 2.5f };
		sprite(billboard, w, q3, 1.5f + t * 1.5f, RGB15(4, 4, 4), (int)(24.0f * (1.0f - t / 3.0f)), puff, id++);
	}
	glBindTexture(GL_TEXTURE_2D, 0);
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK);
	s_stats.drawn = drawn;
	s_stats.lights = lights;
	s_stats.polys = (uint16_t)(tris + skid::drawnPolys());
	s_stats.drawUs = timing::usSince(t0);
}

bool preloadTrafficStep() {
	// Reserve one real road vehicle before optional world display lists fill STREAM.
	bool seeded = false;
	for (const Car& c : g_cars)
		if (c.v.status != STATUS_FREE && c.v.npcDriver) seeded = true;
	if (!seeded && scm_host::rules().streaming) spawnTraffic();
	vehmdl::update();
	for (const Car& c : g_cars) {
		if (c.v.status == STATUS_FREE) continue;
		const Model* m = vehmdl::get(c.v.model);
		if (m && (m->state == STATE_TEXTURES || (m->state == STATE_PENDING && !m->retries)))
			return false;
	}
	return true;
}

void init() {
	static_assert(MAX == contacts::Cars);
	contacts::recent = {};
	removeAll();
	vehmdl::init();
	response={};
	s_trafficFrame = s_trafficPhase = nextCall = nextBarrier = 0;
	s_signalCount=0;
	lastAmbulance=timing::vblanks()-AmbulanceInterval;
	s_stats = {};
	s_trainDelay = 0;
	skid::clear();
	for (Debris& d : s_debris) d.used = false;
	for (Fx& f : s_fx) f.used = false;
}

}
