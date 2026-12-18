#include "game/cutscene.h"

#include <nds.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "audio/audioengine.h"
#include "audio/aestream.h"
#include "game/anim.h"
#include "game/animstore.h"
#include "game/cj.h"
#include "game/carrec.h"
#include "game/scm_host.h"
#include "game/collision.h"
#include "game/hud/chud.h"
#include "game/hud/radar.h"
#include "game/peds.h"
#include "game/pedmodel.h"
#include "game/player.h"
#include "game/streaming.h"
#include "game/text/gxt.h"
#include "game/vehicle.h"
#include "game/vehicledata.h"
#include "game/vehiclemodel.h"
#include "game/world.h"
#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/input.h"
#include "platform/timing.h"
#include "render/sprite2d.h"

namespace cutscene {

static const Shot* s_shots;
static uint8_t s_count;
static uint32_t s_start, s_total;
static bool s_enabled = true; // Session preference survives new games.
bool enabled() { return s_enabled; }
void setEnabled(bool on) { s_enabled = on; }

static bool s_skipped, s_intro1;
static bool s_original, s_ready, s_placed, s_haveReturn, s_next;
static uint8_t s_stage;
static int s_cutArea;
static uint32_t s_audioTrack;
static char s_curName[20];
static char s_nextName[20];
static char s_chainAfter[20];
static int s_nextArea;
static int s_animBlock;
// Hold csplay through cast and world streaming until CJ owns a reference.
static animstore::Clip* s_pendingPlayer;
static float s_offset[3], s_root[3], s_return[4];
static uint32_t s_animTick, s_playerVisibleFrom;
static constexpr int MAX_CAM_KEYS = 128;
static constexpr int MAX_ACTORS = 12;
static constexpr int MAX_CARS = 4;
static constexpr float OBJ_Z_OFFSET = 1.0f; // CCutsceneMgr::SetupCutsceneToStart: ms_cutsceneOffset.z += 1.f

struct ScalarKey { uint16_t time; float val, incoming, outgoing; bool inValid, outValid; };
static ScalarKey s_scalar[2][MAX_CAM_KEYS];
static uint8_t s_scalarCount[2];
struct CamKey { uint16_t time; float xyz[3], incoming[3], outgoing[3]; bool inValid, outValid; };
static CamKey s_camera[2][MAX_CAM_KEYS];
static uint8_t s_camCount[2];
struct Subtitle { uint16_t from, to; char key[16]; };
static Subtitle s_subtitles[32];
static uint8_t s_subCount;
struct Actor {
	char model[24];
	char animation[24];
	bool cutsceneModel;
	bool playing = false;
	int handle = -1;
	animstore::Clip* clip = nullptr;
	anim::Player player{};
	s32 world[anim::MAX_NODES * 12]{};
};
static Actor s_actors[MAX_ACTORS];
static uint8_t s_numActors;
static int s_actorStage;
static uint32_t s_actorWaitAt;
struct CarActor {
	char model[24];
	char animation[24];
	int vehModelId = 0;
	int id = -1;
	animstore::Clip* clip = nullptr;
	bool hasPrev = false;
	float prevPos[3] = {};
};
struct AttachBinding {
	int8_t propSlot;
	int8_t parentSlot;
	int16_t boneId;
};
static CarActor s_cars[MAX_CARS];
static uint8_t s_numCars;
static AttachBinding s_attach[8];
static uint8_t s_numAttach;
static int s_carStage;
static uint32_t s_carWaitAt;

static int resolveCutVehicleModelId(const char* name) {
	if (!strcasecmp(name, "cstaxi92") || !strcasecmp(name, "taxi")) return 420;
	if (!strcasecmp(name, "cscopcarla92") || !strcasecmp(name, "copcarla")) return 596;
	if (!strcasecmp(name, "csgreenwoo92") || !strcasecmp(name, "greenwoo")) return 492;
	if (!strcasecmp(name, "csglendale92") || !strcasecmp(name, "glendale")) return 466;
	if (!strcasecmp(name, "cspicador92") || !strcasecmp(name, "picador")) return 600;
	if (!strcasecmp(name, "csbmx92") || !strcasecmp(name, "bmx")) return 481;
	if (!strcasecmp(name, "csvoodoo92") || !strcasecmp(name, "voodoo")) return 412;
	return 0;
}

static bool resolveStockPedFallback(const char* csName, char* out, size_t cap) {
	struct Map { const char* cs; const char* ped; };
	static const Map k_map[] = {
		{ "cstenpenny", "tenpen" }, { "cshernandez", "hern" }, { "cspulaski", "pulaski" },
		{ "cssmoke", "smoke" }, { "cssweet", "sweet" },
		{ "cskendl", "kendl" }, { "csogloc", "ogloc" }, { "csbdup", "bdup" },
		{ "cscesar", "cesar" }, { "cswoozie", "wuzimu" }, { "cstruth", "truth" },
	};
	for (const Map& m : k_map) {
		if (!strcasecmp(csName, m.cs)) {
			snprintf(out, cap, "%s", m.ped);
			return true;
		}
	}
	return false;
}

static uint32_t audioTrackForScene(const char* name) {
	if (!strcasecmp(name, "prolog1")) return 706;
	if (!strcasecmp(name, "prolog3")) return 708;
	if (!strcasecmp(name, "intro1a")) return 703;
	if (!strcasecmp(name, "intro1b")) return 704;
	if (!strcasecmp(name, "intro2a")) return 705;
	return 0;
}

static int defaultAreaForScene(const char* name) {
	if (!strcasecmp(name, "prolog1")) return 14;
	if (!strcasecmp(name, "intro1a")) return 3;
	if (!strcasecmp(name, "intro2a")) return 2;
	return 0;
}

static void positionCar(CarActor& car, uint32_t time) {
	if (car.id < 0 || !car.clip) return;
	s32 pos[3], quat[4];
	if (!anim::clipRootPose(animstore::entry(car.clip), time, pos, quat)) return;
	const float qlen = sqrtf((float)quat[0] * quat[0] + (float)quat[1] * quat[1] +
	                         (float)quat[2] * quat[2] + (float)quat[3] * quat[3]);
	if (qlen > 1.0f) {
		const float inv = 4096.0f / qlen;
		for (int k = 0; k < 4; k++) quat[k] = (s32)((float)quat[k] * inv);
	}
	s32 m[9];
	anim::quatToMat(quat, m);
	const float right[3] = { m[0] / 4096.0f, m[1] / 4096.0f, m[2] / 4096.0f };
	const float fwd[3] = { m[3] / 4096.0f, m[4] / 4096.0f, m[5] / 4096.0f };
	const float up[3] = { m[6] / 4096.0f, m[7] / 4096.0f, m[8] / 4096.0f };
	const float wx = s_offset[0] + pos[0] / 4096.0f;
	const float wy = s_offset[1] + pos[1] / 4096.0f;
	const float wz = s_offset[2] + OBJ_Z_OFFSET + pos[2] / 4096.0f;
	if (car.hasPrev) {
		const float ds = (wx - car.prevPos[0]) * fwd[0] + (wy - car.prevPos[1]) * fwd[1] + (wz - car.prevPos[2]) * fwd[2];
		veh::advanceCutsceneWheels(car.id, ds);
	}
	car.prevPos[0] = wx; car.prevPos[1] = wy; car.prevPos[2] = wz;
	car.hasPrev = true;
	veh::positionCutscene(car.id, wx, wy, wz, right, fwd, up);
}

// INTRO switches from .cut actors to two CVehicleRecording paths.
static bool s_ride;
static carrec::Track s_paths[2];
static scm::CameraView s_rideView;
static float s_leadX, s_leadY;
void streamingLead(float& x, float& y) {
	if (s_original && s_ride) { x = s_leadX; y = s_leadY; }
}
static constexpr unsigned SECOND_LEG = 24551 + 13000;
static constexpr unsigned DROP = SECOND_LEG + 29125;
static constexpr unsigned RIDE_FRAMES = (SECOND_LEG + 32665) * 60 / 1000 + 1;

static void releaseCars() {
	if (s_ride) {
		for (int i = 0; i < 2; ++i) {
			s_paths[i].stop();
			scm_host::recordings().remove(scm_host::host(), 706 + i);
		}
		s_ride = false;
	}
	for (CarActor& car : s_cars) {
		if (car.id >= 0) veh::remove(car.id);
		animstore::release(car.clip);
		car.id = -1;
		car.clip = nullptr;
		car.hasPrev = false;
	}
	s_carStage = 0;
	s_numCars = 0;
	s_numAttach = 0;
}

static void releasePendingPlayer() {
	animstore::release(s_pendingPlayer);
	s_pendingPlayer = nullptr;
}

static void releaseActors() {
	releasePendingPlayer();
	for (Actor& a : s_actors) {
		animstore::release(a.clip);
		pedmodel::release(a.handle);
		a.clip = nullptr;
		a.handle = -1;
		a.playing = false;
	}
	radar::releaseSceneAnimations();
}

void reset() {
	clearAppends();
	s_skipped = false;
	releaseCars();
	releaseActors();
	s_shots = nullptr;
	s_count = 0;
	s_start = s_total = 0;
	s_original = s_ready = s_placed = false;
	s_haveReturn = s_next = false;
	s_chainAfter[0] = s_nextName[0] = 0;
	s_stage = s_subCount = 0;
	s_numActors = 0;
	s_animBlock = animstore::NO_BLOCK;
	s_actorStage = 0;
}

static void begin(uint32_t total) {
	s_skipped = false;
	s_start = timing::vblanks();
	s_total = total;
	chud::invalidate();
	audio::setGameActive(false);
	if (s_original && s_audioTrack) aestream::play(s_audioTrack, 0.0f, false, false);
	hud::log("cutscene: start %s (%lu frames)", s_curName[0] ? s_curName : "shot", (unsigned long)total);
}

bool start(const Shot* shots, uint8_t count) {
	if (!s_enabled || active() || !shots || !count || count > 16) return false;
	uint32_t total = 0;
	for (uint8_t i = 0; i < count; i++) {
		if (!shots[i].frames) return false;
		total += shots[i].frames;
	}
	if (total > 60 * 120) return false;
	s_shots = shots;
	s_count = count;
	begin(total);
	return true;
}

void stop() {
	if (active()) {
		const bool original = s_original;
		const bool follow = original && !s_skipped && s_nextName[0] != '\0' && timing::vblanks() - s_start >= s_total;
		s_original = false;
		s_shots = nullptr;
		s_count = 0;
		s_total = 0;
		if (original) {
			aestream::stop();
			releaseCars();
			releaseActors();
			s_actorStage = 0;
			cj::setCutsceneBlock(animstore::NO_BLOCK);
			player::teleport(s_return[0], s_return[1], s_return[2], s_return[3]);
			if (!follow && world::area() != 0) world::setArea(0);
			if (!follow) { s_nextName[0] = '\0'; s_haveReturn = false; }
			col::resetScene();
			s_ready = s_placed = false;
			s_next = follow;
		}
		chud::invalidate();
		audio::setGameActive(true);
		hud::log("cutscene: finished");
	}
}
bool active() { return s_shots || s_original; }
bool isOriginal() { return s_original; }
void queueNext(const char* name, int area) {
	if (name && name[0]) snprintf(s_nextName, sizeof s_nextName, "%s", name);
	else s_nextName[0] = '\0';
	s_nextArea = area;
}
bool triggerChain(const char* first, const char* second) {
	if (!first || !first[0]) return false;
	if (!s_enabled) {
		clearAppends();
		s_skipped = true;
		return false;
	}
	snprintf(s_nextName, sizeof s_nextName, "%s", first);
	s_nextArea = defaultAreaForScene(first);
	if (second && second[0]) snprintf(s_chainAfter, sizeof s_chainAfter, "%s", second);
	else s_chainAfter[0] = '\0';
	s_next = true;
	return true;
}
const char* nextQueuedName() { return s_nextName[0] ? s_nextName : "prolog3"; }
int nextQueuedArea() { return s_nextArea; }
int sceneArea() { return s_cutArea; }
bool takeNextOriginal() {
	const bool next = s_next;
	s_next = false;
	return next;
}
bool originalReady() { return s_ready && s_placed; }

// INTRO1 uses authored camera and actor tracks. No physics or camera casts
// need collision around the moving shot target while gameplay is suspended.
bool needsCollision() {
	return !originalReady() || !s_intro1;
}

static void evalOriginalCam(uint32_t elapsed, float eye[3], float target[3], float* fovY, float* rollDeg);

static void syncAnchor(uint32_t elapsed) {
	float eye[3], target[3];
	evalOriginalCam(elapsed, eye, target, nullptr, nullptr);
	player::setCutsceneAnchor(target[0], target[1], target[2]);
}

bool wasSkipped() { return s_skipped; }
void clearSkip() { s_skipped = false; }
bool skipPressed(uint32_t keysDown) {
	return (keysDown & (input::PAUSE | input::PRIMARY | input::SECONDARY)) != 0;
}

// INTRO uses long roadside shots. Keep the rails close enough for the DS
// sector cache and follow the recorded vehicle between the authored turns.
static void rideCamera(unsigned ms, const float pos[3]) {
	static constexpr scm::CameraTrack<3> rail{{2374.16f,-1308.25f,25.62f}, {2375.67f,-1390.43f,26.08f},
	                                          0,6800,true,false,false};
	static constexpr scm::CameraTrack<3> pan{{2305.54f,-1384.75f,23.2f}, {2303.52f,-1384.39f,23.06f},
	                                         0,5700,true,false,false};
	static constexpr scm::CameraTrack<3> aim{{2300.96f,-1380.94f,23.5f}, {2300.96f,-1380.94f,24.1f},
	                                         0,5700,true,true,false};
	static constexpr scm::CameraTrack<1> zoom{{75.f},{62.f},0,5700,true,true,false};
	auto& view=s_rideView;
	view.fov=scm::CameraView::DefaultFov;
	view.roll=0;
	if (ms>=9500 && ms<16200) {
		rail.sampleAt(ms-9500,view.eye);
	} else if (ms>=32300 && ms<SECOND_LEG) {
		pan.sampleAt(ms-32300,view.eye);
		aim.sampleAt(ms-32300,view.target);
		zoom.sampleAt(ms-32300,&view.fov);
	} else if (ms>=48000 && ms<51600) {
		view.eye[0]=2163.08f;
		view.eye[1]=-1387.76f;
		view.eye[2]=23.84f;
	} else if (ms>=23500 && ms<29500 && s_cars[1].id>=0) {
		float yaw=0, pitch=0;
		scm::cameraShake(1,ms-23500,6000,1.25f,yaw,pitch,view.roll);
		view.target[1]+=yaw*9.f;
		view.target[2]+=pitch*9.f;
	}
	// Cast from the subject, not the distant aiming point beyond the car.
	scm::CameraView safe=view;
	if (ms<DROP-450) {
		memcpy(safe.target,pos,sizeof safe.target);
		safe.target[2]+=.35f;
	}
	scm_host::host().clipCamera(safe);
	memcpy(view.eye,safe.eye,sizeof view.eye);
}

static void updateRide(unsigned frame) {
	const unsigned ms = frame * 1000 / 60;
	auto& path = s_paths[ms >= SECOND_LEG];
	const unsigned at = ms >= SECOND_LEG ? ms - SECOND_LEG : ms;
	if (at > path.time) path.advance(at - (unsigned)path.time);
	float pos[3], r[3], f[3], velocity[3];
	path.sample(pos, r, f, velocity);
	const float up[] = {0, 0, 1};
	auto& car = s_cars[0];
	if (car.hasPrev)
		veh::advanceCutsceneWheels(car.id, (pos[0]-car.prevPos[0])*f[0] + (pos[1]-car.prevPos[1])*f[1]);
	memcpy(car.prevPos, pos, sizeof pos);
	car.hasPrev = true;
	veh::positionCutscene(car.id, pos[0], pos[1], pos[2], r, f, up);

	// Southbound track at Jefferson. Keep the consist clear before path 707.
	const float right[] = {-1,0,0}, south[] = {0,-1,0};
	const float trainY = -1257.5f - (ms > 10000 ? (ms-10000)*.009f : 0.f);
	for (int i = 1; i < s_numCars; ++i)
		if (s_cars[i].id >= 0)
			veh::positionCutscene(s_cars[i].id, 2284.9f, trainY + (i-1)*18.f, 24.55f, right, south, up);

	const auto& v = *veh::get(car.id);
	float seat[] = {.45f,-.65f,0.f}, passenger[3];
	if (const auto* model = vehmdl::get(v.model)) vehmdl::passengerPosition(*model, 2, seat);
	veh::toWorld(v, seat, passenger);
	const unsigned roll = DROP - 300;
	const float lead = at >= path.duration() || ms >= roll ? 0.f : 30.f;
	s_leadX = velocity[0] * lead;
	s_leadY = velocity[1] * lead;
	if (ms >= roll - 350 && ms < roll + 1500) {
		const int t = (int)ms - (int)roll;
		veh::setDoor(car.id, veh::DOOR_RR, t < 0 ? (350+t)/350.f : (850-t)/350.f);
	}
	const unsigned phase = ms < roll ? 0 : ms < roll+1100 ? 1 : ms < roll+2450 ? 2 : 3;
	const char* anim = !phase ? "CAR_sitp" : phase == 1 ? "CAR_rollout_RHS" :
	                   phase == 2 ? "getup" : cj::motion().idle;
	const cj::Clip clip = {anim, 1, phase == 0 || phase == 3, phase == 1, false, !frame, 0};
	cj::pose(&clip, 1);
	if (frame > s_animTick) cj::advance(frame - s_animTick);
	s_animTick = frame;
	if (!phase) {
		player::setCutsceneAnchor(passenger[0], passenger[1], passenger[2]-cj::lift());
		player::g.heading = veh::heading(v);
	} else {
		const float t = phase == 1 ? (ms-roll)/1100.f : 1.f;
		player::setCutsceneAnchor(2235.9f + 3.47f*t, -1259.4f - 2.54f*t, 22.94f);
		player::g.heading = 4.76f;
	}

	// Car-relative shots keep the subject inside the DS streaming window.
	const bool crossing = ms >= 20700 && ms < SECOND_LEG;
	const bool front = ms < 6000 || (ms >= 12900 && ms < 20700) ||
	                   (ms >= 45500 && ms < 54400);
	const float side = crossing ? -3.f : front ? 2.5f : -1.8f;
	const float back = front ? 5.2f : -6.f;
	for (int i = 0; i < 2; ++i) {
		s_rideView.eye[i] = pos[i] + side*r[i] + back*f[i];
		s_rideView.target[i] = pos[i] + (crossing ? 3.f : 0.f)*f[i];
	}
	s_rideView.eye[2] = pos[2] + (crossing ? 2.6f : front ? 1.1f : 2.f);
	s_rideView.target[2] = pos[2] + .35f;
	if (ms >= DROP - 450) {
		s_rideView.eye[0] = 2233.f;
		s_rideView.eye[1] = -1260.6f;
		s_rideView.eye[2] = 24.6f;
		s_rideView.target[0] = player::g.x;
		s_rideView.target[1] = player::g.y;
		s_rideView.target[2] = 23.7f;
	}
	rideCamera(ms,pos);
}

void update(uint32_t keysDown) {
	if (!active()) return;
	const uint32_t elapsed = timing::vblanks() - s_start;
	if (s_original && s_ride && elapsed < s_total) updateRide(elapsed);
	else if (s_original && elapsed < s_total) {
		const uint32_t dt = elapsed - s_animTick;
		if (dt) {
			cj::advance(dt);
			for (Actor& a : s_actors)
				if (a.playing) anim::advance(a.player, dt);
			for (int i = 0; i < s_numCars; i++) positionCar(s_cars[i], elapsed);
			syncAnchor(elapsed);
			s_animTick = elapsed;
		}
	}
	if (elapsed > 12 && elapsed < s_total && skipPressed(keysDown)) {
		s_skipped = true;
		hud::log("cutscene: skipped");
		stop();
	} else if (elapsed >= s_total) stop();
}

static uint8_t shotAt(uint32_t& elapsed) {
	uint8_t i = 0;
	while (i + 1 < s_count && elapsed >= s_shots[i].frames) {
		elapsed -= s_shots[i].frames;
		i++;
	}
	return i;
}

const char* caption() {
	if (!active()) return nullptr;
	uint32_t elapsed = timing::vblanks() - s_start;
	if (s_original) {
		for (int i = 0; i < s_subCount; i++)
			if (elapsed >= s_subtitles[i].from && elapsed < s_subtitles[i].to)
				return (const char*)TheText.get(s_subtitles[i].key);
		return nullptr;
	}
	return s_shots[shotAt(elapsed)].caption;
}

static float evalScalarTrack(int track, uint32_t elapsed, float fallback) {
	const uint8_t count = s_scalarCount[track];
	if (!count) return fallback;
	const ScalarKey* keys = s_scalar[track];
	int k = 0;
	while (k + 1 < count && elapsed > keys[k + 1].time) k++;
	const int next = k + 1 < count ? k + 1 : k;
	const float t = next == k || keys[next].time == keys[k].time ? 0.0f :
		(float)(elapsed - keys[k].time) / (keys[next].time - keys[k].time);
	const bool spline = next != k && keys[k].outValid && keys[next].inValid;
	const float u = 1.0f - t;
	return spline ?
		u * u * u * keys[k].val + 3.0f * u * u * t * keys[k].outgoing +
		3.0f * u * t * t * keys[next].incoming + t * t * t * keys[next].val :
		keys[k].val + (keys[next].val - keys[k].val) * t;
}

static void evalOriginalCam(uint32_t elapsed, float eye[3], float target[3], float* fovY, float* rollDeg) {
	float* out[2] = { eye, target };
	for (int track = 0; track < 2; track++) {
		const CamKey* keys = s_camera[track];
		int k = 0;
		while (k + 1 < s_camCount[track] && elapsed > keys[k + 1].time) k++;
		const int next = k + 1 < s_camCount[track] ? k + 1 : k;
		const float t = next == k || keys[next].time == keys[k].time ? 0.0f :
			(float)(elapsed - keys[k].time) / (keys[next].time - keys[k].time);
		const bool spline = next != k && keys[k].outValid && keys[next].inValid;
		const float u = 1.0f - t;
		for (int j = 0; j < 3; j++)
			out[track][j] = s_offset[j] + (spline ?
				u * u * u * keys[k].xyz[j] + 3.0f * u * u * t * keys[k].outgoing[j] +
				3.0f * u * t * t * keys[next].incoming[j] + t * t * t * keys[next].xyz[j] :
				keys[k].xyz[j] + (keys[next].xyz[j] - keys[k].xyz[j]) * t);
	}
	if (fovY) {
		// SA .dat stores horizontal FOV (degrees); convert to 4:3 vertical FOV for gluPerspective.
		float fovH = evalScalarTrack(0, elapsed, 70.0f);
		if (!isfinite(fovH) || fovH < 20.0f) fovH = 20.0f;
		if (fovH > 110.0f) fovH = 110.0f;
		float fy = 2.0f * atanf(tanf(fovH * (0.5f * 3.14159265f / 180.0f)) * (192.0f / 256.0f)) * (180.0f / 3.14159265f);
		if (fy < 18.0f) fy = 18.0f;
		if (fy > 85.0f) fy = 85.0f;
		*fovY = fy;
	}
	if (rollDeg) {
		float roll = evalScalarTrack(1, elapsed, 0.0f);
		if (!isfinite(roll) || fabsf(roll) > 90.0f) roll = 0.0f;
		*rollDeg = roll;
	}
}

bool view(float eye[3], float target[3], float* fovY, float* rollDeg) {
	if (!active()) return false;
	uint32_t elapsed = timing::vblanks() - s_start;
	if (s_original && s_ride) {
		memcpy(eye, s_rideView.eye, sizeof s_rideView.eye);
		memcpy(target, s_rideView.target, sizeof s_rideView.target);
		if (fovY) *fovY = s_rideView.fov==scm::CameraView::DefaultFov ? 60.f :
			atanf(.75f*tanf(s_rideView.fov*(3.14159265f/360.f)))*(360.f/3.14159265f);
		if (rollDeg) *rollDeg = s_rideView.roll;
		return true;
	}
	if (s_original) {
		evalOriginalCam(elapsed, eye, target, fovY, rollDeg);
		return true;
	}
	if (fovY) *fovY = 60.0f;
	if (rollDeg) *rollDeg = 0.0f;
	const uint8_t i = shotAt(elapsed);
	const Shot& a = s_shots[i];
	const Shot& b = s_shots[i + (i + 1 < s_count ? 1 : 0)];
	const float t = i + 1 < s_count ? (float)elapsed / a.frames : 0.0f;
	for (int j = 0; j < 3; j++) {
		eye[j] = a.eye[j] + (b.eye[j] - a.eye[j]) * t;
		target[j] = a.target[j] + (b.target[j] - a.target[j]) * t;
	}
	return true;
}

static bool readTrack(FILE* f, int section) {
	char line[256];
	if (!fgets(line, sizeof line, f)) return false;
	const int n = atoi(line);
	if (n < 2 || n > MAX_CAM_KEYS) return false;
	for (int i = 0; i < n; i++) {
		if (!fgets(line, sizeof line, f)) return false;
		float v[10];
		char* p = line;
		for (int j = 0; j < (section >= 2 ? 10 : 4); j++) {
			char* end;
			char* start = p;
			v[j] = strtof(start, &end);
			if (end == start) return false;
			p = strchr(end, ',');
			if (!p) return false;
			p++;
		}
		if (section < 2) {
			ScalarKey& k = s_scalar[section][i];
			if (!isfinite(v[0]) || v[0] < 0.0f || v[0] > 120.0f) return false;
			k.time = (uint16_t)(v[0] * 60.0f + 0.5f);
			if (!isfinite(v[1]) || fabsf(v[1]) > 360.0f) return false;
			k.val = v[1];
			k.incoming = v[2];
			k.outgoing = v[3];
			k.inValid = isfinite(k.incoming) && fabsf(k.incoming) <= 360.0f;
			k.outValid = isfinite(k.outgoing) && fabsf(k.outgoing) <= 360.0f;
			if (i && k.time < s_scalar[section][i - 1].time) return false;
		} else {
			CamKey& k = s_camera[section - 2][i];
			if (!isfinite(v[0]) || v[0] < 0.0f || v[0] > 120.0f) return false;
			k.time = (uint16_t)(v[0] * 60.0f + 0.5f);
			for (int j = 0; j < 3; j++) {
				if (!isfinite(v[j + 1]) || fabsf(v[j + 1]) > 500.0f) return false;
				k.xyz[j] = v[j + 1];
			}
			k.inValid = k.outValid = true;
			for (int j = 0; j < 3; j++) {
				k.incoming[j] = v[j + 4];
				k.outgoing[j] = v[j + 7];
				k.inValid &= isfinite(k.incoming[j]) && fabsf(k.incoming[j]) <= 500.0f;
				k.outValid &= isfinite(k.outgoing[j]) && fabsf(k.outgoing[j]) <= 500.0f;
			}
			if (i && k.time < s_camera[section - 2][i - 1].time) return false;
		}
	}
	if (section < 2) s_scalarCount[section] = (uint8_t)n;
	else s_camCount[section - 2] = (uint8_t)n;
	return fgets(line, sizeof line, f) && line[0] == ';';
}

// CCutsceneMgr::AppendToNextCutscene, bounded by the existing cast pools.
struct ExtraModel { char model[24], animation[24]; };
static ExtraModel s_extra[4];
static unsigned s_extraCount;

void clearAppends() { s_extraCount = 0; }

void appendModel(const char* model, const char* animation) {
	if (!enabled() || !*model || !*animation || s_extraCount >= 4) return;
	if (strpbrk(model, "/\\:") || strpbrk(animation, "/\\:")) return;
	auto& item = s_extra[s_extraCount++];
	snprintf(item.model, sizeof item.model, "%s", model);
	snprintf(item.animation, sizeof item.animation, "%s", animation);
}

void getOffset(float* xyz) {
	if (s_ready) memcpy(xyz, s_offset, sizeof s_offset);
}

static void addModel(const char* mdlName, const char* animName) {
	if (!strcasecmp(mdlName, "csplay")) return; // CJ driven by cj::startCutsceneClip
	const int vehId = resolveCutVehicleModelId(mdlName);
	if (vehId > 0) {
		if (s_numCars < MAX_CARS) {
			CarActor& car = s_cars[s_numCars++];
			car = {};
			snprintf(car.model, sizeof car.model, "%s", mdlName);
			snprintf(car.animation, sizeof car.animation, "%s", animName);
			car.vehModelId = vehId;
		}
	} else if (s_numActors < MAX_ACTORS) {
		Actor& a = s_actors[s_numActors++];
		a = {};
		char stockPed[24];
		bool stock = resolveStockPedFallback(mdlName, stockPed, sizeof stockPed);
		// The converted scene meshes cost fewer polygons than the street peds.
		if (stock) {
			ds::PackEntry entry;
			char file[32];
			snprintf(file, sizeof file, "%s.dff", mdlName);
			stock = !streaming::g_cutscene.find(file, entry);
		}
		if (stock) {
			snprintf(a.model, sizeof a.model, "%s", stockPed);
			a.cutsceneModel = false;
		} else {
			snprintf(a.model, sizeof a.model, "%s", mdlName);
			a.cutsceneModel = true;
		}
		snprintf(a.animation, sizeof a.animation, "%s", animName);
	}
}

bool preloadOriginal(const char* name) {
	const unsigned extraCount = s_extraCount;
	clearAppends();
	releaseCars();
	releaseActors();
	s_actorStage = 0;
	s_ready = false;
	s_scalarCount[0] = s_scalarCount[1] = 0;
	s_camCount[0] = s_camCount[1] = s_subCount = 0;
	s_numActors = s_numCars = s_numAttach = 0;
	if (!name || strlen(name) > 16) return false;
	for (const char* p = name; *p; p++)
		if (!(*p >= 'a' && *p <= 'z') && !(*p >= '0' && *p <= '9')) return false;
	// A player can enable scenes in the pause menu after skipping the prologue.
	if (!streaming::g_cutscene.isOpen()) streaming::g_cutscene.open("game:/models/cutscene.dspk");
	const bool prologueStreet = !strcmp(name, "prolog3");
	s_intro1 = !strcmp(name, "intro1a") || !strcmp(name, "intro1b");
	snprintf(s_curName, sizeof s_curName, "%s", name);
	s_stage = strcmp(name, "prolog1") == 0 ? 0 : 1;
	s_cutArea = defaultAreaForScene(name);
	s_audioTrack = audioTrackForScene(name);
	if (!strcmp(name, "policeride")) {
		s_ride = s_ready = true;
		s_total = RIDE_FRAMES;
		s_animBlock = animstore::NO_BLOCK;
		s_carWaitAt = timing::vblanks();
		for (int id = 706; id <= 707; ++id) scm_host::recordings().request(id);
		// INTRO locals 43..66 (duration) and 68..91 (start), in milliseconds.
		static constexpr struct { unsigned start, duration; const char* key; } lines[] = {
			{0,3050,"PRO@24"}, {3150,2530,"PRO@25"}, {6000,1600,"PRO@26"},
			{9190,1530,"PRO@49"}, {10810,5510,"PRO@27"}, {16600,2560,"PRO@28"},
			{21000,1350,"PRO@29"}, {23500,3760,"PRO@30"}, {27260,2450,"PRO@30B"},
			{30700,3620,"PRO@31"}, {35000,1440,"PRO@33"}, {36750,1739,"PRO@32"},
			{38489,2450,"PRO@34"}, {40939,971,"PRO@35"}, {41910,1320,"PRO@36"},
			{43230,1342,"PRO@37"}, {44572,1747,"PRO@38"}, {46700,2355,"PRO@40"},
			{49500,4400,"PRO@41"}, {55900,3111,"PRO@43"}, {59500,3400,"PRO@44"},
			{62900,1180,"PRO@45"}, {64080,1700,"PRO@47"}, {65780,2500,"PRO@46"}
		};
		for (auto& line : lines) {
			auto& sub = s_subtitles[s_subCount++];
			sub.from = line.start * 60 / 1000;
			sub.to = (line.start + line.duration) * 60 / 1000;
			strcpy(sub.key, line.key);
		}
		return true;
	}
	char path[64], line[256];
	snprintf(path, sizeof path, "game:/anim/cuts/%s.cut", name);
	FILE* f = fopen(path, "rb");
	bool offset = false;
	enum Sec { SEC_NONE, SEC_MODEL, SEC_TEXT, SEC_ATTACH } sec = SEC_NONE;
	while (f && fgets(line, sizeof line, f)) {
		if (sscanf(line, "offset %f %f %f", &s_offset[0], &s_offset[1], &s_offset[2]) == 3)
			offset = true;
		if (!strncmp(line, "model", 5)) { sec = SEC_MODEL; continue; }
		if (!strncmp(line, "text", 4)) { sec = SEC_TEXT; continue; }
		if (!strncmp(line, "attach", 6)) { sec = SEC_ATTACH; continue; }
		if (sec != SEC_NONE && !strncmp(line, "end", 3)) { sec = SEC_NONE; continue; }
		if (sec == SEC_MODEL) {
			int slotFlag = 0;
			char mdlName[24] = {}, animName[24] = {};
			if (sscanf(line, "%d , %23[^,\r\n ] , %23[^,\r\n ]", &slotFlag, mdlName, animName) == 3) {
				addModel(mdlName, animName);
			}
		} else if (sec == SEC_TEXT && s_subCount < 32) {
			unsigned from, duration;
			char key[16];
			if (sscanf(line, "%u,%u,%15[A-Za-z0-9@_]", &from, &duration, key) == 3 &&
			    from < 120000 && duration < 120000 && from + duration <= 120000) {
				Subtitle& sub = s_subtitles[s_subCount++];
				sub.from = (uint16_t)(from * 60 / 1000);
				sub.to = (uint16_t)((from + duration) * 60 / 1000);
				snprintf(sub.key, sizeof sub.key, "%s", key);
			}
		} else if (sec == SEC_ATTACH && s_numAttach < 8) {
			int propId = -1, parentId = -1, boneId = 0;
			if (sscanf(line, "%d, %d, %d", &propId, &parentId, &boneId) == 3 && propId >= 0 && parentId >= 0) {
				s_attach[s_numAttach++] = { (int8_t)propId, (int8_t)parentId, (int16_t)boneId };
			}
		}
	}
	if (f) fclose(f);
	if (!offset) return false;
	for (unsigned i = 0; i < extraCount; ++i)
		addModel(s_extra[i].model, s_extra[i].animation);
	snprintf(path, sizeof path, "game:/anim/cuts/%s.dat", name);
	f = fopen(path, "rb");
	bool camera = f != nullptr;
	for (int i = 0; camera && i < 4; i++) camera = readTrack(f, i);
	if (f) fclose(f);
	if (!camera || !s_camCount[0] || !s_camCount[1]) return false;
	// In PROLOG3 the taxi obscures CJ in the two opening shots. Keep
	// advancing his pose clock, then submit him from the overhead cut.
	constexpr int overheadKey = 6;
	s_playerVisibleFrom = prologueStreet && s_camCount[0] > overheadKey ? s_camera[0][overheadKey].time : 0;
	s_total = s_camera[0][s_camCount[0] - 1].time;
	if (s_total < 60 || s_total > 60 * 120) return false;
	snprintf(path, sizeof path, "game:/anim/cuts/%s.ifp", name);
	s_animBlock = animstore::findBlock(name);
	if (s_animBlock == animstore::NO_BLOCK) s_animBlock = animstore::openFile(path);
	animstore::Clip* clip = animstore::acquire(s_animBlock, "csplay");
	if (!clip) return false;
	s32 root[3];
	const bool valid = anim::clipRootStart(animstore::entry(clip), root);
	if (valid) {
		for (int i = 0; i < 3; i++) s_root[i] = root[i] / 4096.0f;
		s_pendingPlayer = clip;
	} else animstore::release(clip);
	s_ready = valid;
	if (valid && s_chainAfter[0] && strcasecmp(name, s_chainAfter) != 0) {
		snprintf(s_nextName, sizeof s_nextName, "%s", s_chainAfter);
		s_nextArea = defaultAreaForScene(s_chainAfter);
		s_chainAfter[0] = '\0';
	}
	hud::log("cutscene: %s %s (%u actors, %u cars)", name, valid ? "loaded" : "invalid", s_numActors, s_numCars);
	return valid;
}

bool preloadActorsStep() {
	if (!s_ready || !s_placed) return true;
	if (s_ride) {
		auto& bank = scm_host::recordings();
		bank.service(scm_host::host(), "game:/data/paths/carrec.img");
		if (bank.loaded(706) && bank.loaded(707)) {
			for (int i = 0; i < 2; ++i) s_paths[i].start(*bank.find(706 + i), false, false);
			return true;
		}
		if (timing::vblanks() - s_carWaitAt < 300) return false;
		hud::log("INTRO: missing recording");
		player::teleport(s_return[0], s_return[1], s_return[2], s_return[3]);
		reset();
		return true;
	}
	if (!s_actorStage) {
		peds::suspendForCutscene();
		pedmodel::discardUnused();
		for (int i = 0; i < s_numActors; i++) {
			Actor& a = s_actors[i];
			a.handle = pedmodel::requestCutscene(a.model, a.cutsceneModel);
		}
		s_actorStage = 1;
		s_actorWaitAt = timing::vblanks();
		return false;
	}
	pedmodel::update();
	bool waiting = false;
	for (int i = 0; i < s_numActors; i++) {
		const Actor& a = s_actors[i];
		const pedmodel::Model* m = pedmodel::get(a.handle);
		waiting |= m && m->state != pedmodel::STATE_READY && m->state != pedmodel::STATE_FAILED;
	}
	if (waiting && timing::vblanks() - s_actorWaitAt < 180) return false;
	for (int i = 0; i < s_numActors; i++) {
		Actor& a = s_actors[i];
		const pedmodel::Model* m = pedmodel::get(a.handle);
		anim::Clip track{};
		if (m && pedmodel::ready(a.handle)) {
			if (s_intro1 || !strcmp(s_curName, "prolog3"))
				track = animstore::readSceneClip(s_animBlock, a.animation, radar::allocSceneAnimation);
			if (!track) {
				a.clip = animstore::acquire(s_animBlock, a.animation);
				track = animstore::entry(a.clip);
			}
		}
		a.playing = track && anim::play(a.player, m->skel, track);
		if (a.playing) {
			a.player.loop = 0;
			hud::log("cutscene actor %s: ready", a.model);
		} else {
			hud::log("cutscene actor %s: missing h=%d state=%d clip=%d",
			         a.model, a.handle, m ? m->state : -1, (bool)track);
			animstore::release(a.clip);
			pedmodel::release(a.handle);
			a.clip = nullptr;
			a.handle = -1;
		}
	}
	return true;
}

bool preloadVehiclesStep() {
	if (!s_ready || !s_placed) return true;
	if (s_ride && !s_carStage) {
		const int models[] = {596, 537, 569, 569};
		for (int model : models) {
			auto& car = s_cars[s_numCars++];
			const int ix = vehdata::findModel(model);
			snprintf(car.model, sizeof car.model, "%d", model);
			car.id = ix < 0 ? -1 : veh::spawn(ix, player::g.x, player::g.y, player::g.z, 0);
		}
		s_carStage = 1;
		s_carWaitAt = timing::vblanks();
		return false;
	}
	if (!s_carStage) {
		for (int i = 0; i < s_numCars; i++) {
			CarActor& car = s_cars[i];
			car.clip = animstore::acquire(s_animBlock, car.animation);
			const int index = vehdata::findModel(car.vehModelId);
			if (car.clip && index >= 0)
				car.id = veh::spawn(index, s_offset[0], s_offset[1], s_offset[2], 0.0f, -1, car.model);
			positionCar(car, 0);
		}
		s_carStage = 1;
		s_carWaitAt = timing::vblanks();
		return false;
	}
	vehmdl::update();
	bool waiting = false;
	for (int i = 0; i < s_numCars; i++) {
		CarActor& car = s_cars[i];
		if (car.id < 0) continue;
		const veh::Vehicle* v = veh::get(car.id);
		const vehmdl::Model* m = v ? vehmdl::get(v->model) : nullptr;
		if (m && (m->state == vehmdl::STATE_PENDING || m->state == vehmdl::STATE_TEXTURES)) waiting = true;
		else if (!veh::prepareCutscene(car.id)) {
			hud::log("cutscene car %s: missing", car.model);
			veh::remove(car.id);
			car.id = -1;
		}
	}
	if (waiting && timing::vblanks() - s_carWaitAt < 180) return false;
	if (waiting)
		for (int i = 0; i < s_numCars; i++) {
			CarActor& car = s_cars[i];
			const veh::Vehicle* v = veh::get(car.id);
			if (!v || vehmdl::ready(v->model)) continue;
			hud::log("cutscene car %s: timed out", car.model);
			veh::remove(car.id);
			car.id = -1;
		}
	for (int i = 0; i < s_numCars; i++)
		if (s_cars[i].id >= 0) hud::log("cutscene car %s: ready", s_cars[i].model);
	if (s_ride && s_cars[1].id < 0) {
		for (int i = 2; i < s_numCars; ++i) {
			if (s_cars[i].id >= 0) veh::remove(s_cars[i].id);
			s_cars[i].id = -1;
		}
	}
	if (s_ride && s_cars[0].id < 0) {
		player::teleport(s_return[0], s_return[1], s_return[2], s_return[3]);
		reset();
	}
	return true;
}

bool placeOriginal() {
	if (!s_ready || s_placed) return false;
	if (!s_haveReturn) {
		s_return[0] = player::g.x;
		s_return[1] = player::g.y;
		s_return[2] = player::g.z;
		s_return[3] = player::g.heading;
		s_haveReturn = true;
	}
	if (s_ride) player::setCutsceneAnchor(2431.61f, -1254.06f, 23.55f);
	else syncAnchor(0);
	s_placed = true;
	return true;
}

bool startOriginal() {
	if (!s_ready || !s_placed || active()) return false;
	s_original = true;
	s_animTick = 0;
	if (s_ride) {
		peds::suspendForCutscene();
		veh::get(s_cars[0].id)->npcDriver = true;
		updateRide(0);
		begin(s_total);
		return true;
	}
	cj::setCutsceneBlock(s_animBlock);
	cj::startCutsceneClip("csplay");
	releasePendingPlayer();
	for (Actor& a : s_actors)
		if (a.playing) anim::setTime(a.player, 0);
	for (int i = 0; i < s_numCars; i++) positionCar(s_cars[i], 0);
	syncAnchor(0);
	peds::suspendForCutscene();
	begin(s_total);
	return true;
}

void drawPlayer(float x, float y, float z) {
	if (s_original && s_ride) {
		cj::draw(player::g.x-x, player::g.y-y, player::g.z-z, player::g.heading);
		return;
	}
	if (!s_original || s_animTick < s_playerVisibleFrom) return;
	cj::drawCutscene(s_offset[0] - x, s_offset[1] - y, s_offset[2] + OBJ_Z_OFFSET - z);
}

void drawActors(float x, float y, float z) {
	if (!s_original || s_ride) return;
	float eye[3], target[3], fovY = 60.0f;
	if (!view(eye, target, &fovY)) return;
	const float dir[3] = { target[0] - eye[0], target[1] - eye[1], target[2] - eye[2] };
	const float dirLength = sqrtf(dir[0] * dir[0] + dir[1] * dir[1] + dir[2] * dir[2]);
	const float coneTan = tanf(fovY * (0.5f * 3.14159265f / 180.0f)) * (256.0f / 192.0f) * 1.15f;
	MATRIX_STORE = pedmodel::SLOT_VIEW;
	for (int ai = 0; ai < s_numActors; ai++) {
		Actor& a = s_actors[ai];
		const pedmodel::Model* m = pedmodel::get(a.handle);
		if (!a.playing || !m || !pedmodel::ready(a.handle)) continue;
		s32 root[3];
		if (dirLength > 0.001f && anim::rootTranslation(a.player, m->skel, a.player.time, root)) {
			const float dx = s_offset[0] + root[0] / 4096.0f - eye[0];
			const float dy = s_offset[1] + root[1] / 4096.0f - eye[1];
			const float dz = s_offset[2] + OBJ_Z_OFFSET + root[2] / 4096.0f - eye[2];
			const float forward = (dx * dir[0] + dy * dir[1] + dz * dir[2]) / dirLength;
			const float pad = m->skel->numBones <= 4 ? 1.5f : 3.5f;
			const float radius = (forward > 0.0f ? forward * coneTan : 0.0f) + pad;
			if (forward < -pad || forward > 80.0f ||
			    dx * dx + dy * dy + dz * dz - forward * forward > radius * radius) continue;
		}
		mem::Scratch scratch;
		anim::Local* local = (anim::Local*)scratch.alloc(sizeof(anim::Local) * m->skel->numBones);
		if (!local) continue;
		anim::sampleLocal(m->skel, a.player, local);
		const anim::Local* poses = local;
		const s32 weight = 4096;
		anim::blendWorld(m->skel, &poses, &weight, 1, a.world);
		MATRIX_RESTORE = pedmodel::SLOT_VIEW;
		glTranslatef(s_offset[0] - x, s_offset[2] + OBJ_Z_OFFSET - z, -(s_offset[1] - y));
		glRotatef(-90.0f, 1.0f, 0.0f, 0.0f);
		// Apply .cut `attach` prop-to-bone binding if this actor/prop attaches to an evaluated parent bone
		for (int bi = 0; bi < s_numAttach; bi++) {
			const AttachBinding& ab = s_attach[bi];
			if (ab.propSlot == ai && ab.parentSlot >= 0 && ab.parentSlot < ai) {
				const pedmodel::Model* pm = pedmodel::get(s_actors[ab.parentSlot].handle);
				if (pm && pm->skel) {
					for (int b = 0; b < pm->skel->numBones; b++) {
						if (pm->skel->nodes[b].boneId == ab.boneId) {
							glMultMatrix4x3((const m4x3*)(s_actors[ab.parentSlot].world + b * 12));
							break;
						}
					}
				}
				break;
			}
		}
		MATRIX_STORE = pedmodel::SLOT_ENTITY;
		pedmodel::draw(*m, a.world);
	}
	MATRIX_RESTORE = pedmodel::SLOT_VIEW;
	pedmodel::endDraw();
}

#ifdef SANOPENDREAS_DEBUG
uint32_t elapsed() { return active() ? timing::vblanks() - s_start : 0; }
uint32_t total() { return s_total; }
uint8_t stage() { return s_stage; }
void debugAssets(int& actors,int& cast,int& cars,int& vehicles) {
	actors=cars=0;
	cast=s_numActors;
	vehicles=s_numCars;
	for (int i=0; i<cast; ++i)
		if (s_actors[i].playing && pedmodel::ready(s_actors[i].handle)) ++actors;
	for (int i=0; i<vehicles; ++i) {
		const auto* v=veh::get(s_cars[i].id);
		if (s_cars[i].clip && v && vehmdl::ready(v->model)) ++cars;
	}
}
void debugSeek(uint32_t frame) {
	if (!s_original) return;
	if (frame > s_total) frame = s_total;
	s_start = timing::vblanks() - frame;
	s_animTick = frame;
	cj::setCutsceneTime((int32_t)frame);
	for (Actor& a : s_actors)
		if (a.playing) anim::setTime(a.player, (int32_t)frame);
	for (int i = 0; i < s_numCars; i++) positionCar(s_cars[i], frame);
	syncAnchor(frame);
}
#endif

void drawOverlay() {
	if (!active()) return;
	uint32_t elapsed = timing::vblanks() - s_start;
	sprite::beginFrame();
	sprite::rect({ 0, 0, 640, 46 }, { 0, 0, 0 });
	sprite::rect({ 0, 434, 640, 480 }, { 0, 0, 0 });
	const uint32_t remaining = elapsed < s_total ? s_total - elapsed : 0;
	uint32_t fade = elapsed < 15 ? 15 - elapsed : remaining < 15 ? 15 - remaining : 0;
	if (fade) {
		sprite::alpha((uint8_t)(fade * 31 / 15));
		sprite::rect({ 0, 0, 640, 480 }, { 0, 0, 0 });
	}
	sprite::endFrame();
}

}
