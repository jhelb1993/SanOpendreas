#pragma once

#include "game/text/gxt.h"

// CTheZones-lite: parses data/info.zon and resolves the smallest zone box
// containing a world point, returning its GXT key (like CTheZones::FindZone).
namespace zones {

const GxtChar* nameAt(float x, float y); // GXT string or nullptr
void scriptName(float x,float y,float z,bool info,char out[8]);
int infoCount();
int infoAt(float x,float y);
int findInfo(const char* label, int16_t bounds[4]); // info.zon index or -1, integer DPED bounds
int cityAt(float x, float y, float z);
bool contains(const char* label, float x, float y, float z, bool infoKey);
void preload();                          // parse info.zon now (loading screen)

}
