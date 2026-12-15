#include "audio/audioengine.h"
#include "backend/camera_math.h"

#include <nds.h>
#include <stdio.h>

#include "assets/ds_formats.h"
#include "mem/mem.h"
#include "audio/aeambience.h"
#include "audio/aeaudio.h"
#include "audio/aebankloader.h"
#include "audio/aehardware.h"
#include "audio/aepedaudio.h"
#include "audio/aesoundmanager.h"
#include "audio/aestream.h"
#include "audio/aevehicleaudio.h"
#include "audio/aeweaponaudio.h"
#include "audio/aeweatheraudio.h"
#include "audio/audiozones.h"
#include "game/menu/menu.h"
#include "game/scm_host.h"
#include "game/sfx.h"
#include "game/player.h"
#include "hud/hud.h"
#include "platform/timing.h"

namespace audio {

static bool s_init, s_game;
static int s_gameStep;
static float s_listenerZ;
static Stats s_stats;

Stats& stats() { return s_stats; }


void statsLine(char* buf, int n) {
	const aesound::Stats& ss = aesound::stats();
	const aebank::Stats& bs = aebank::stats();
	const aestream::Stats& st = aestream::stats();
	snprintf(buf, n,
	         "aud: snd=%u/%u start=%lu drop=%lu stolen=%lu miss=%lu lim=%u | cache=%u %luK pin=%u q=%u fail=%u loads=%lu "
	         "evict=%lu oom=%lu | steps=%lu land=%lu swing=%lu shots=%lu thunder=%lu | rain=%.0f trk=%ld dec=%lu under=%lu | "
	         "us=%lu (mgr %lu bank %lu strm %lu) hw=%04lx",
	         ss.active, ss.physical, (unsigned long)ss.started, (unsigned long)ss.dropped, (unsigned long)ss.stolen,
	         (unsigned long)ss.missing, ss.minGain * 100u / 4096u, bs.resident, (unsigned long)(bs.bytes >> 10), bs.pinned, bs.queued, bs.failed,
	         (unsigned long)bs.loads, (unsigned long)bs.evictions, (unsigned long)bs.oom, (unsigned long)s_stats.footsteps,
	         (unsigned long)s_stats.landings, (unsigned long)s_stats.swings, (unsigned long)s_stats.shots, (unsigned long)s_stats.thunders,
	         aeweather::rainVolume(), st.trackId == ~0u ? -1L : (long)st.trackId, (unsigned long)st.decoded,
	         (unsigned long)st.underruns, (unsigned long)s_stats.serviceUs, (unsigned long)ss.serviceUs,
	         (unsigned long)bs.serviceUs, (unsigned long)st.serviceUs, (unsigned long)aehw::activeMask());
}
float listenerZ() { return s_listenerZ; }

void init() {
	if (s_init) return;
	s_init = true;
	aehw::init();
	aesound::init();
	aebank::init();
	ae::loadEventVolumes();
}

static bool s_enabled = true;
bool enabled() { return s_enabled; }

static void queueGameSounds() {
	aeped::preload();
	aeweather::preload();
	aeweapon::prepare(player::g.weaponType);
}

// CAECutsceneTrackManager::PreloadBeatTrack. Script IDs index gBeatTrackLookup,
// while DSST keeps the original TrakLkup.dat indices.
static constexpr uint8_t beatTracks[] = {180,175,178,179,177,175,175,175,175,176,184,183,182,181};
static struct {
	uint32_t track, duration, elapsed, last;
	ds::BeatRow* rows;
	int count, next;
	bool playing, paused, audible;
} beat;

void stopBeat() {
	if (beat.audible && aestream::track() == beat.track) aestream::stop();
	mem::free(beat.rows);
	beat = {};
}

void preloadBeat(int id) {
	stopBeat();
	if ((unsigned)id >= sizeof beatTracks / sizeof beatTracks[0]) return;
	beat.track = beatTracks[id];
	beat.duration = aestream::beatDurationMs(beat.track);
	if (!beat.duration) return;
	char path[48];
	snprintf(path, sizeof path, "game:/audio/streams/%lu.dbet", (unsigned long)beat.track);
	FILE* file = fopen(path, "rb");
	if (!file) return;
	ds::BeatHeader h{};
	if (fread(&h, sizeof h, 1, file) == 1 && h.magic == DS_FOURCC('D','B','E','T') &&
	    h.version == 1 && h.count && h.count <= 1000) {
		beat.rows = (ds::BeatRow*)mem::alloc(h.count * sizeof(ds::BeatRow), mem::TAG_AUDIO);
		if (beat.rows && fread(beat.rows, sizeof(ds::BeatRow), h.count, file) == h.count)
			beat.count = h.count;
	}
	fclose(file);
}

// CAEAudioHardware::GetBeatInfo, offset zero is the next marker.
void beatProximity(int offset, int& time, int& type, int& index) {
	time = type = 0;
	index = -1;
	if (!beat.playing || offset < -10 || offset >= 10) return;
	while (beat.next < beat.count && beat.rows[beat.next].timeMs < (int)beat.elapsed) ++beat.next;
	const int i = beat.next + offset;
	if (i < 0 || i >= beat.count) return;
	index = i;
	type = beat.rows[i].type;
	time = beat.rows[i].timeMs - (int)beat.elapsed;
}

int beatStatus() { return beat.playing ? 3 : beat.track ? 2 : 0; }

void playBeat() {
	if (!beat.track || beat.playing) return;
	if (!beat.duration) { stopBeat(); return; }
	beat.playing = true;
	beat.last = timing::vblanks();
	if (enabled() && s_game) {
		aeambience::reset();
		aestream::setFreqFactor(1.f);
		beat.audible = aestream::play(beat.track, 0.f, false, false);
		if (beat.audible && beat.paused) aestream::freeze(true);
	}
}

void pauseBeat(bool paused) { beat.paused = paused; }

static bool serviceBeat(bool menu) {
	if (!beat.playing) return false;
	const uint32_t now = timing::vblanks();
	const uint32_t delta = now - beat.last;
	beat.last = now;
	if (beat.audible && aestream::track() != beat.track) { stopBeat(); return false; }
	if (beat.audible) {
		aestream::freeze(menu || beat.paused);
		beat.elapsed = aestream::playTimeMs();
	} else if (!menu && !beat.paused) {
		// Keep script timing running even with Sounds off.
		beat.elapsed += delta * 1000 / 60;
	}
	if (beat.elapsed >= beat.duration) { stopBeat(); return false; }
	return beat.audible;
}

void setEnabled(bool on) {
	if (s_enabled == on) return;
	s_enabled = on;
	if (!on) {
		beat.audible = false;
		aeweather::reset();
		aeambience::reset();
		aesound::cancelAll();
		aeveh::resetSounds();
		aestream::releaseRing();
		aebank::releaseSamples();
		s_stats.serviceUs = 0;
	} else {
		if (s_gameStep >= 4) {
			aestream::reserve();
			aebank::reserveCache();
		}
		sfx::queueMenuSounds();
		if (s_game) queueGameSounds();
	}
}

// CAudioEngine::InitialisePostLoading: everything the first in-game frame
// plays is resident before the loading screen goes away
bool initGameStep() {
	switch (s_gameStep) {
	case 0: aeped::loadSurfaceAudio(); break;
	case 1: audiozones::load(); break;
	case 2:
		if (enabled()) queueGameSounds();
		break;
	case 3:
		aebank::service(6000);
		if (!aebank::idle()) return false;
		hud::log("audio: %u sounds %luK resident", (unsigned)aebank::stats().resident,
		         (unsigned long)(aebank::stats().bytes >> 10));
		break;
	case 4:
		if (enabled()) {
			aestream::reserve();
			aebank::reserveCache();
		}
		return true;
	default: return true;
	}
	++s_gameStep;
	return false;
}

void setGameActive(bool on) {
	if (s_game == on) return;
	s_game = on;
	if (!on) {
		stopBeat();
		aeweather::reset();
		aeambience::reset();
		aesound::cancelOwner(aesound::OWNER_PED);
		aesound::cancelOwner(aesound::OWNER_WEAPON);
		aesound::cancelOwner(aesound::OWNER_SPEECH);
	}
}

// The chase camera of renderer::draw / player::updateCamera in SA axes
// (x east, y north, z up): yaw 0 looks north, pitch > 0 looks down.
static void updateListener() {
	const float y = player::camYaw(), p = player::camPitch(), d = player::camDist();
	// libnds' table sine (angle: 32768 per turn): soft-float sinf is ~2k cycles each
	const int ay = (int)(y * (32768.0f / 6.2831853f)), ap = (int)(p * (32768.0f / 6.2831853f));
	const CameraAngles angles{sinLerp((s16)ay), cosLerp((s16)ay), sinLerp((s16)ap), cosLerp((s16)ap)};
	CameraAxes axes;
	cameraListener(&angles, &axes);
	const auto& fwd = axes.forward;
	const float target[3] = { player::g.x, player::g.y, player::viewZ() + player::camLookH() };
	const float eye[3] = { target[0] - fwd[0] * d, target[1] - fwd[1] * d, target[2] - fwd[2] * d };
	s_listenerZ = eye[2];
	// GetPositionRelativeToCamera's offset uses the distance to the ped origin
	aesound::setListener(eye, axes.right, fwd, axes.up, d);
}

void service() {
	if (!s_init) return;
	const bool paused = s_game && FrontEndMenuManager.m_bMenuActive;
	const bool music = serviceBeat(paused);
	if (!enabled()) return;
	const u32 t0 = timing::ticks();
	const auto& fx=scm_host::rules().presentation;
	const int fade=s_game && !paused ? scm_host::vm().fade().alpha : 0;
	// The faders use log10f. Recompute only when the menu or a fade changes a step.
	static int lastEffects = -1, lastMusic = -1;
	const int effects = fx.musicVolume(FrontEndMenuManager.m_nSfxVolume, fade);
	const int musicLevel = fx.musicVolume(FrontEndMenuManager.m_nMusicVolume, fade);
	if (effects != lastEffects) aesound::setEffectsVolume(lastEffects = effects);
	if (musicLevel != lastMusic) aestream::setMusicVolume(lastMusic = musicLevel);
	aesound::setPaused(paused);
	if (s_game) {
		updateListener();
		if (!paused) {
			audiozones::update(false, player::g.x, player::g.y, s_listenerZ);
			aeweather::service();
		}
		if (!music) aeambience::service(paused);
	}
	aebank::service(s_game ? 1500 : 4000);
	aesound::service();
	aestream::service();
	s_stats.serviceUs = timing::usSince(t0);
}

}
