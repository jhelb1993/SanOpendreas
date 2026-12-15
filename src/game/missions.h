#pragma once

#include <stdint.h>

namespace missions {

void init();
void spawnIntroBike();
void vehicleRemoved(int id);
void update(bool interact = false);
uint8_t completed();
bool newGame();
void setPendingYolo(bool enabled);
bool yoloMode();
uint8_t objective();
const char* title();
const char* instruction();
bool entryAllowed(const char* name, float x, float y);
bool pointAllowed(float x, float y);
bool busy();
bool active();
void drawFade();
bool saveNow();
bool saveSlot(int slot);
bool loadSlot(int slot);
void setPendingLoadSlot(int slot);

}
