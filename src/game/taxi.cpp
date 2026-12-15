#include "game/taxi.h"

#include <stdio.h>
#include "game/hud/radar.h"
#include "game/peddata.h"
#include "game/player.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/vehicle.h"
#include "platform/timing.h"

namespace taxi {

static constexpr int BLIP = 13;
enum Stage { Idle, Search, Pickup, Boarding, Drive, Exit, Paid, End };
static unsigned completed;
static struct Job {
	Stage stage = Idle;
	int car = 0, actor = 0, seconds = -1;
	unsigned last = 0, left = 0, retry = 0, tip = 0;
	float x = 0, y = 0, z = 0;
	bool tapped = false;
	char heading[32] = {}, message[32] = {};
	const char* hint = nullptr;
} job;

unsigned fares() { return completed; }
bool active() { return job.stage != Idle && job.stage != End; }
const char* title() { return job.heading; }
const char* instruction() { return job.hint; }
void tap() { if (job.hint && job.stage != End) job.tapped = true; }

// The SCM host owns the temporary ride handle and all seat reservations.
static void release() {
	auto& host = scm_host::host();
	if (job.actor && host.doesCharExist(job.actor)) {
		if (!host.isCharDead(job.actor)) host.taskStand(job.actor, 0);
		host.releaseChar(job.actor);
	}
	job.actor = 0;
	radar::clearBlip(BLIP);
}

void reset(unsigned count) {
	// Called after SCM teardown or reset, when old actor handles are invalid.
	job = {};
	completed = count;
	radar::clearBlip(BLIP);
}

static bool finish(const char* text) {
	release();
	job = {};
	if (text) {
		job.stage = End;
		job.last = timing::vblanks();
		job.left = 120;
		snprintf(job.heading, sizeof job.heading, "TAXI");
		job.hint = text;
		sfx::back();
	}
	return false;
}

static float distance2(float x, float y, float z) {
	x -= player::g.x;
	y -= player::g.y;
	z -= player::g.z;
	return x*x + y*y + z*z;
}

// Copy coordinates once. The road page may be recycled during the trip.
static bool destination() {
	float best = 65.f * 65.f;
	peddata::forRoadNodesNear(player::g.x, player::g.y, 180.f, [&](int i) {
		const auto* n = peddata::roadNode(i);
		if (!n || !(n->flags >> 4) ||
		    (n->flags & (peddata::ROAD_SWITCHED_OFF | peddata::ROAD_BLOCK | peddata::ROAD_WATER))) return true;
		const float x = peddata::nodeX(n), y = peddata::nodeY(n), z = peddata::nodeZ(n);
		const float d = distance2(x, y, z);
		if (d > best && d <= 180.f * 180.f && z > player::g.z - 20 && z < player::g.z + 20) {
			best = d;
			job.x = x; job.y = y; job.z = z;
		}
		return true;
	});
	return best > 65.f * 65.f;
}

static void change(Stage next, unsigned seconds, const char* hint) {
	job.stage = next;
	job.left = seconds * 60;
	job.seconds = -1;
	job.hint = hint;
}

bool update(bool allowed) {
	auto& host = scm_host::host();
	const auto* v = player::driving() ? veh::get(player::vehicleId()) : nullptr;
	const bool cab = v && v->status == veh::STATUS_PLAYER && scm::CarMods::taxi(v->modelId);
	if (!allowed || player::g.health <= 0 || player::isBusted()) {
		if (job.hint) finish(nullptr);
		return false;
	}
	if (!cab && !active()) {
		if (job.hint) finish(nullptr);
		return false;
	}
	const bool tapped = job.tapped;
	job.tapped = false;
	const unsigned now = timing::vblanks();
	unsigned dt = now - job.last;
	job.last = now;
	if (dt > 12) dt = 1;
	if (job.stage == Idle) {
		if (!tapped) {
			if (!job.hint) {
				snprintf(job.heading, sizeof job.heading, "TAXI");
				snprintf(job.message, sizeof job.message, "Tap to start  %u/50", completed);
				job.hint = job.message;
			}
			return false;
		}
		job.car = host.carUsing(1);
		if (!job.car) return finish("Taxi unavailable");
		change(Search, 60, "Find fares / Tap quit");
		sfx::select_();
	} else if (job.stage == End) {
		if (job.left <= dt) job = {};
		else job.left -= dt;
		return false;
	} else if (!cab || !host.isPlayerInCar(job.car) || tapped) return finish("Cancelled");

	if (job.stage == Paid) {
		if (job.left > dt) { job.left -= dt; return true; }
		change(Search, 60, "Find fares / Tap quit");
	}
	if (job.left <= dt) return finish("Time up");
	job.left -= dt;
	if (job.actor && (!host.doesCharExist(job.actor) || host.isCharDead(job.actor)))
		return finish("Fare lost");
	const auto* m = v->moveSpeed;
	const bool stopped = m[0]*m[0] + m[1]*m[1] < .0004f;
	switch (job.stage) {
	case Search:
		if (job.retry > dt) { job.retry -= dt; break; }
		job.retry = 30;
		job.actor = scm_host::taxiCustomer();
		if (!job.actor) break;
		host.taskStand(job.actor, -1);
		change(Pickup, 45, "Pick up / Tap quit");
		[[fallthrough]];
	case Pickup:
		if (!host.getCharPos(job.actor, job.x, job.y, job.z)) return finish("Fare lost");
		radar::setBlip(BLIP, job.x, job.y, "", 50, 255, 90);
		if (!stopped || distance2(job.x, job.y, job.z) > 9.f * 9.f) break;
		host.taskEnterPassenger(job.actor, job.car, 18000, -1);
		change(Boarding, 20, "Wait for passenger");
		break;
	case Boarding:
		if (!host.charInCar(job.actor, job.car)) {
			if (!host.carUsing(job.actor)) return finish("Cannot board");
			break;
		}
		if (!destination()) return finish("No route");
		radar::setBlip(BLIP, job.x, job.y, "", 255, 190, 30);
		change(Drive, 90, "Drop off / Tap quit");
		sfx::select_();
		break;
	case Drive:
		if (!host.charInCar(job.actor, job.car)) return finish("Fare lost");
		if (!stopped || distance2(job.x, job.y, job.z) > 11.f * 11.f) break;
		host.taskLeaveCar(job.actor, job.car);
		change(Exit, 15, "Wait for exit");
		break;
	case Exit: {
		if (host.charInCar(job.actor, job.car)) break;
		const int pay = 50 + job.tip;
		release();
		auto& cash = player::g.money;
		cash = cash > 99999999 - pay ? 99999999 : cash + pay;
		if (completed < 50) ++completed;
		snprintf(job.heading, sizeof job.heading, "FARE +$%d", pay);
		snprintf(job.message, sizeof job.message, "Taxi %u/50", completed);
		change(Paid, 3, completed == 50 ? "Taxi boost unlocked" : job.message);
		sfx::select_();
		return true;
	}
	default: break;
	}
	const int seconds = (job.left + 59) / 60;
	if (job.stage == Drive) job.tip = seconds;
	if (seconds != job.seconds) {
		job.seconds = seconds;
		snprintf(job.heading, sizeof job.heading, "TAXI  %d:%02d", seconds / 60, seconds % 60);
	}
	return true;
}

}
