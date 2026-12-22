#include "audio/zone_track.h"
#include "audio/aeambience.h"

#include <math.h>

#include "audio/aeaudio.h"
#include "audio/aesoundmanager.h"
#include "audio/aestream.h"
#include "audio/audiozones.h"
#include "game/weather.h"

namespace aeambience {

static int s_track = -1;      // m_RequestedSettings.TrackID while starting/playing
static int s_want = -1;
static int s_failed = -1;
static int s_mission = -1;

void missionTrack(int command) {
	if (command > 0) s_mission = command;
	else if (!command || s_mission == -command) s_mission = -1;
}
static float s_volume = ae::VOLUME_SILENCE;

void reset() {
	aestream::stop();
	s_track = s_want = s_mission = -1;
	s_volume = ae::VOLUME_SILENCE;
}

int wantedTrack() { return s_want; }

// UpdateAmbienceTrackAndVolume's audio zone -> track table (radio zones excluded)
static int trackForZone(int zone, float& vol) {
	float sx, sy, sz;
	if (zone==4) vol=-6.0f;
	if (zone==5 || zone==10) {
		if (audiozones::activeSphere(sx, sy, sz))
			vol = aesound::distanceAttenuation(aesound::distanceToListener(sx, sy, sz) * 0.2f) - 6.0f;
	}
	return audiozones::track(zone);
}

void service(bool paused) {
	// CheckForPause: the track freezes (silent) while the menu is up
	aestream::setFreqFactor(paused ? 0.0f : 1.0f);
	if (paused) return;

	float vol = -6.0f;
	int want = -1;
	if (s_mission >= 0) want = s_mission;
	else if (weather::g.sandstorm > 0.0f) {
		want = 167;   // the desert storm loop
		vol = log10f(2.0f) * log2f(weather::g.sandstorm);
	} else {
		want = trackForZone(audiozones::activeZone(), vol);
	}
	s_want = want;

	if (s_track != want) {
		// FadeOutAndStop, then STARTING at -34 dB for the new one
		if (aestream::playing()) {
			s_volume -= 0.4f;
			if (s_volume <= -40.0f) {
				aestream::stop();
				s_track = -1;
			}
		} else if (want >= 0 && want != s_failed) {
			s_volume = -34.0f;
			s_track = aestream::play((uint32_t)want, s_volume, true) ? want : -1;
			if (s_track < 0) s_failed = want;   // not in the build: don't retry every frame
		} else {
			s_track = -1;
		}
	} else if (want >= 0) {
		s_volume = s_volume < vol ? (s_volume + 1.0f < vol ? s_volume + 1.0f : vol)
		                          : (s_volume - 1.0f > vol ? s_volume - 1.0f : vol);
	}
	aestream::setVolume(s_volume);
}

}
