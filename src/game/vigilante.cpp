#include "game/vigilante.h"

#include <stdio.h>
#include "game/hud/radar.h"
#include "game/player.h"
#include "game/scm_traffic.h"
#include "game/sfx.h"
#include "game/vehicle.h"
#include "platform/save.h"
#include "platform/timing.h"

namespace vigilante {

// DS side job. Borrow one CCarCtrl traffic driver, leaving the story blip in slot 15.
static constexpr int BLIP = 14, LEVELS = 12;
static uint16_t best, stops;
static struct Run {
	int car = -1, level = 0, seconds = -1;
	unsigned remaining = 0, held = 0, delay = 0, last = 0;
	bool tapped = false, lost = false, offered = false;
	char heading[32] = {}, message[40] = {};
	const char* hint = nullptr;
} run;

bool active() { return run.level != 0; }
bool target(int id) { return id >= 0 && run.car == id; }
const char* title() { return run.hint ? run.heading : nullptr; }
const char* instruction() { return run.hint; }
void tap() { if (active() || run.offered) run.tapped = true; }

void removed(int id) {
	if (!target(id)) return;
	run.car = -1;
	run.lost = true;
	radar::clearBlip(BLIP);
}

void reset(const save::Progress* p) {
	run = {};
	radar::clearBlip(BLIP);
	best = p ? p->vigilanteBest : 0;
	stops = p ? p->vigilanteStops : 0;
}

void saveProgress(save::Progress& p) {
	p.vigilanteBest = best;
	p.vigilanteStops = stops;
}

static void finish(const char* reason) {
	run = {};
	radar::clearBlip(BLIP);
	run.last = timing::vblanks();
	if (reason) {
		run.delay = 150;
		snprintf(run.heading, sizeof run.heading, "VIGILANTE");
		run.hint = reason;
		sfx::back();
	}
}

static void nextLevel() {
	++run.level;
	run.seconds = -1;
	run.remaining = (90 - 4 * (run.level - 1)) * 60;
	run.held = 0;
}

static void arrest() {
	// A detained driver leaves traffic without triggering a carjacking crime.
	veh::setDriver(run.car, false);
	run.car = -1;
	radar::clearBlip(BLIP);
	const int reward = 100 * run.level;
	auto& cash = player::g.money;
	cash = cash > 99999999 - reward ? 99999999 : cash + reward;
	if (stops < 65535) ++stops;
	if (run.level > best) best = run.level;
	snprintf(run.heading, sizeof run.heading, "LEVEL %d CLEAR", run.level);
	snprintf(run.message, sizeof run.message, "+$%d   Stops %u", reward, unsigned(stops));
	run.hint = run.message;
	run.delay = 150;
	if (run.level == LEVELS) {
		if (player::g.maxArmour < 150) player::g.maxArmour = 150;
		run.level = 0;
		snprintf(run.heading, sizeof run.heading, "VIGILANTE DONE");
	} else nextLevel();
	sfx::select_();
}

static float distance2(const veh::Vehicle& v) {
	const float x = v.pos[0] - player::g.x, y = v.pos[1] - player::g.y, z = v.pos[2] - player::g.z;
	return x*x + y*y + z*z;
}

static bool eligible(const veh::Vehicle& v) {
	return v.status == veh::STATUS_PHYSICS && v.npcDriver && !v.policePursuit &&
	       !v.playerOwned && !v.scriptOwned && !v.scriptDriver && !v.playback &&
	       v.inArea(0) && v.cls == veh::CLS_AUTOMOBILE && !scm::TrafficRules::emergencyModel(v.modelId);
}

static int findCar() {
	float nearest = 75.f * 75.f;
	int id = -1;
	for (int i = 0; i < veh::MAX; ++i) {
		const auto* v = veh::get(i);
		if (!v || !eligible(*v) || !veh::roadTraffic(i) || v->held() || v->health < 500 || v->mods.engineBroken) continue;
		const float d = distance2(*v);
		if (d >= 15.f * 15.f && d < nearest) { nearest = d; id = i; }
	}
	return id;
}

bool update(bool allowed) {
	const auto* car = player::g.inVehicle ? veh::get(player::vehicleId()) : nullptr;
	const bool patrol = car && car->status == veh::STATUS_PLAYER && veh::isPatrolCar(car->modelId);
	if (!allowed || player::isBusted() || player::g.health <= 0) {
		if (run.hint) finish(nullptr);
		return false;
	}
	if (!patrol && !active() && !run.delay) {
		run.offered = run.tapped = false;
		run.hint = nullptr;
		return false;
	}
	const unsigned now = timing::vblanks();
	unsigned dt = now - run.last;
	run.last = now;
	if (dt > 12) dt = 1; // Do not charge paused time on resume.
	const bool tapped = run.tapped;
	run.tapped = false;
	if (active() && (tapped || !patrol)) {
		finish(tapped ? "Cancelled" : "Left patrol car");
		return false;
	}
	if (run.delay) {
		run.delay = run.delay > dt ? run.delay - dt : 0;
		if (run.delay) return active();
		run.hint = nullptr;
	}
	if (!active()) {
		if (!patrol) return false;
		if (!tapped) {
			if (!run.offered) {
				snprintf(run.heading, sizeof run.heading, "VIGILANTE");
				snprintf(run.message, sizeof run.message, "Tap to start  Best %u", unsigned(best));
				run.hint = run.message;
				run.offered = true;
			}
			return false;
		}
		run.offered = false;
		nextLevel();
		dt = 0;
		sfx::select_();
	}
	if (dt >= run.remaining || run.lost) {
		finish(run.lost ? "Target lost" : "Time up");
		return false;
	}
	run.remaining -= dt;
	const int seconds = (run.remaining + 59) / 60;
	if (seconds != run.seconds) {
		run.seconds = seconds;
		snprintf(run.heading, sizeof run.heading, "VIG %d  %d:%02d", run.level, seconds / 60, seconds % 60);
	}
	if (run.car < 0) run.car = findCar();
	const auto* v = veh::get(run.car);
	if (!v) {
		run.hint = "Find traffic / Tap quit";
		return true;
	}
	const float d = distance2(*v);
	if (!eligible(*v) || d > 110.f * 110.f) {
		finish("Target lost");
		return false;
	}
	radar::setBlip(BLIP, v->pos[0], v->pos[1], "", 255, 40, 40);
	const float* m = v->moveSpeed;
	// Suspension movement must not restart the stop timer. Reject falling vehicles separately.
	if (d <= 9.f * 9.f && !v->held() && m[0]*m[0] + m[1]*m[1] < .0001f &&
	    m[2] > -.05f && m[2] < .05f) {
		run.held += dt;
		run.hint = "Hold for 2s / Tap quit";
		if (run.held >= 120) arrest();
	} else {
		run.held = 0;
		run.hint = "Stop red dot / Tap quit";
	}
	return true;
}

}
