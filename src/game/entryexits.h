#pragma once

#include <stdint.h>

namespace entryexits {

struct Entry {
	float entrance[3], entranceAngle, range[2];
	// Reuse the unused DENX float after loading. Keep the IPL flags for reset.
	union { float unused; uint16_t runtimeFlags; };
	float exit[3], exitAngle;
	uint16_t flags;
	int16_t area;
	char name[8];
	uint8_t sky, peds, timeOn, timeOff;
	uint16_t sourceArea, link;
};

struct Marker { float x, y, z; };

bool init();
void reset();
bool unlockAll();
bool unlocked();
void clearGroupWarps();
void resetScriptFlags();
void disableAll(bool disabled);
int nearest(float x, float y, float radius);
int destinationArea(int index);
bool usableOnFoot(int index);
bool blipPosition(int index, int area, float& x, float& y);
int playerEntry();
float limitExitCamera(float distance);
void setPlayerEntry(int index);
int skyColour();
void describe(int index, char name[8], float pos[4]);
void setFlag(int index, int mask, bool enable);
void setNamedFlag(const char* name, int mask, bool enable);
void setGroupWarp(float x, float y, float radius, bool enable);
bool groupWarpEnabled(int index);
bool takeGroupWarp(int& sourceArea);
void setScriptEnabled(const char* name, bool enable);
void setMissionEntrance(const char* name, float x, float y);
bool insideMissionEntrance();
void exportSaveState(int16_t& outsideIdx, uint8_t on[64], uint8_t off[64]);
void importSaveState(int16_t outsideIdx, const uint8_t on[64], const uint8_t off[64]);
int count();
int exteriorCount();
bool update();
bool busy();
bool marker(Marker& out);
int fadeAlpha();               // -1 if there is no fullscreen fade
void drawMarker(float originX, float originY, float originZ);
void drawFade();

}
