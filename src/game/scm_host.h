#pragma once

#include <stdint.h>

#include "game/scm_vm.h"

// Nintendo DS runtime bridge for the GTA SA SCM bytecode VM (src/game/scm_vm.*).
// Connects main.scm + script.img opcodes to player, script peds, vehicles,
// objects, pickups, mission spheres, world, radar, weather, cutscene,
// entry-exit, stats and GXT subsystems within fixed memory pools.
namespace scm_host {

bool init();       // loading job: opens game:/data/script/main.scm + script.img
bool resetForLoad(bool hasGlobals);
bool startCampaign(); // starts real MAIN thread from main.scm
void shutdown();
void sceneTransitionDone();
void update();     // once per in-game frame (VM + pickup collection + blip sync)
void drawWorldEffects(float originX, float originY, float originZ); // pickups + red mission spheres
bool ready();
bool controlOn();
void clearMissionUi();
scm::Vm& vm();
scm::Host& host();
const char* activeText();
#ifdef GTASADS_RYDERTEST
void passengerTrace(int handle, char* buf, int n);
#endif
void statsLine(char* buf, int n);

} // namespace scm_host
