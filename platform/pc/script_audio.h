#pragma once
#include "audio/aesoundmanager.h"

namespace aebank { int missionSample(int bank,int id); }
namespace pc_audio {
void missionAmbience(int track);
void missionPassed(int tune);
void preloadBeat(int id);
void playBeat();
void stopBeat();
void pauseBeat(bool pause);
int beatStatus();
// Keep INTRO camera cuts, subtitles and vehicle recordings on the same clock.
// Ease out mixer jitter. Never block script progression on a stalled device.
struct RideClock {
    unsigned elapsed=0;
    unsigned step(unsigned ms,unsigned played) {
        if (ms && played) {
            const int delta=int(played)-int(elapsed+ms);
            const int limit=int(ms/4);
            if (delta>24) ms+=unsigned(delta>limit ? limit : delta);
            else if (delta< -24 && delta> -250) ms-=unsigned(-delta>limit ? limit : -delta);
        }
        elapsed+=ms;
        return ms;
    }
};
unsigned rideStep(unsigned ms);
void beatProximity(int offset,int& time,int& type,int& index);
int missionTrack();
bool beatPaused();
const aesound::Sound* scriptVoice(int slot);
}
