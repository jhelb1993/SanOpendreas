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
void beatProximity(int offset,int& time,int& type,int& index);
int missionTrack();
bool beatPaused();
const aesound::Sound* scriptVoice(int slot);
}
