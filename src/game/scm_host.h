#pragma once

#include <stdint.h>

#include "game/scm_vm.h"

// Nintendo DS runtime bridge for the GTA SA SCM bytecode VM (src/game/scm_vm.*).
// Connects main.scm + script.img opcodes to player, script peds, vehicles,
// objects, pickups, mission spheres, world, radar, weather, cutscene,
// entry-exit, stats and GXT subsystems within fixed memory pools.
namespace carrec { struct Bank; }
namespace scm_host {
carrec::Bank& recordings();
#ifdef SANOPENDREAS_POLICEFLIGHTTEST
int debugPoliceFlight(bool& light);
#endif
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMEVENTTEST)
unsigned debugDetention();
#endif

// Supplies a world-space movement request to the normal player controller.
int playerWalk(float& dx, float& dy);
bool objectSolid(int h);
bool objectContact(int h,int body,float speed,int vx=0,int vy=0);
bool objectIgnoresVehicle(int object, int vehicle);
void objectPose(int slot, const scm::Object& o, scm::ObjectPose& out);
scm::Garages& garages();
int garageVehicle(int handle);
bool init();       // loading job: opens game:/data/script/main.scm + script.img
bool resetForLoad(bool hasGlobals);
bool startCampaign(); // starts real MAIN thread from main.scm
void shutdown();
void sceneTransitionDone();
void update();     // once per in-game frame (VM + pickup collection + blip sync)
void drawOverlay();
void drawWorldEffects(float originX, float originY, float originZ, float yaw); // pickups + red mission spheres
bool ready();
bool equipmentChord(int model,uint32_t held);
bool controlOn();
int taxiCustomer();
void toggleRecruit();
#ifdef SANOPENDREAS_SCMSEATTEST
void seatTest(unsigned frame);
#endif
void addTrafficPassenger(int id,unsigned roll);
void driverDisplaced(int id);
bool pullDriver(int vehicle, bool low);
void warpGroup(int fromArea);
// Damage hooks use live pool indices. A negative victim ped denotes CJ.
void carDamaged(int vehicle, int sourceCar = -1, bool byPlayer = false, int cause = scm::UnknownDamage);
bool ambientSpeechMuted(int ped);
void pedDamaged(int ped, int sourcePed = -1, int sourceCar = -1, bool byPlayer = false, int cause = scm::UnknownDamage);
void actorRemoved(int worldPed);
bool detainPed(int worldPed);
void clearMissionUi();
scm::Vm& vm();
scm::Host& host();
#ifdef SANOPENDREAS_SCMCHATTEST
int activeSpeechBank();
#endif
const char* activeText();
#ifdef SANOPENDREAS_RYDERTEST
void passengerTrace(int handle, char* buf, int n);
#endif
void statsLine(char* buf, int n);

} // namespace scm_host
