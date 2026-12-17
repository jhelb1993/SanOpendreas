#pragma once
#include "game/ped_types.h"
#include "platform/pc/gameplay.h"

namespace pc_pop {
void loadCycle(pc_world_view& view);
void loadZones(original_world& world);
void resetZones();
void close();
peddata::Zone* scriptZone(const char* key);
peddata::Zone* zonesTable(int& count);
const peddata::Zone* currentZone();
int typeAt(float x,float y);
bool noCops(float x,float y);
const peddata::PopRow* current();
int limit(bool lowEnd);
}
