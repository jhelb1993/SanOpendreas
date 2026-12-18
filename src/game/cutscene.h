#pragma once

#include <stdint.h>

namespace cutscene {

struct Shot {
	float eye[3], target[3];
	uint16_t frames;
	const char* caption;
};

bool enabled();
void setEnabled(bool on);
void reset();
bool start(const Shot* shots, uint8_t count);
void update(uint32_t keysDown);
void stop();
bool active();
bool wasSkipped();
void clearSkip();
bool skipPressed(uint32_t keysDown);
bool isOriginal();
const char* caption();
bool view(float eye[3], float target[3], float* fovY = nullptr, float* rollDeg = nullptr);
void drawOverlay();
void appendModel(const char* model, const char* animation);
void clearAppends();
void getOffset(float* xyz);
bool preloadOriginal(const char* name);
void queueNext(const char* name, int area = 0);
bool triggerChain(const char* first, const char* second = nullptr);
const char* nextQueuedName();
int nextQueuedArea();
int sceneArea();
bool preloadActorsStep();
bool preloadVehiclesStep();
bool placeOriginal();
bool startOriginal();
bool takeNextOriginal();
bool originalReady();
bool needsCollision();
void streamingLead(float& x, float& y);
void drawPlayer(float x, float y, float z);
void drawActors(float x, float y, float z);
#ifdef SANOPENDREAS_DEBUG
uint32_t elapsed();
uint32_t total();
uint8_t stage();
void debugAssets(int& actors,int& cast,int& cars,int& vehicles);
void debugSeek(uint32_t frame);
#endif

}
