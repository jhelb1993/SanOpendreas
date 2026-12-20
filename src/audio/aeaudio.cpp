#include "audio/aeaudio.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "platform/files.h"
#include "platform/log.h"
#include "platform/timing.h"

namespace ae {

// EventVol.dat stores signed dB per eAudioEvents. Raw SCRIPT sample
// numbers (2000+) are not mix events.
#ifdef ARM9
static constexpr int EVENT_VOLUMES = 256;
#else
static constexpr int EVENT_VOLUMES = 1191;
#endif
static int8_t s_eventVol[EVENT_VOLUMES];

void loadEventVolumes() {
	for (auto& volume:s_eventVol) volume=0;
	FILE* f = files::open("game:/audio/config/eventvol.dat", "rb");
	if (!f) {
		logging::message("\x1b[33maudio: eventvol.dat missing\x1b[39m");
		return;
	}
	if (fread(s_eventVol, 1, EVENT_VOLUMES, f) != EVENT_VOLUMES) logging::message("\x1b[33maudio: eventvol short\x1b[39m");
	fclose(f);
}

float defaultVolume(int event) {
	return event >= 0 && event < EVENT_VOLUMES ? (float)s_eventVol[event] : 0.0f;
}

float audioLog10(float p) { return p >= 0.00001f ? log10f(p) : -5.0f; }

int randInt(int lo, int hi) { return hi <= lo ? lo : lo + rand() % (hi - lo + 1); }
float randFloat(float lo, float hi) { return lo + (hi - lo) * (float)(rand() & 0x7FFF) / 32767.0f; }
bool chance(float p) { return p >= 1.0f || (float)(rand() & 0x7FFF) < p * 32768.0f; }
uint32_t timeMs() { return timing::vblanks() * 50u / 3u; }

}
