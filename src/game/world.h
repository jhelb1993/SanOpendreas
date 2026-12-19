#pragma once

#include "game/world_area.h"

namespace col { struct Near; }
namespace roadprops { struct Impact; }
namespace scm { struct WorldEvents; }

#include <stdint.h>

// Streamed map (CWorld + CStreaming + CRenderer, heavily reduced). The map
// placement is baked offline into data/world.dwld (tools/portable/worldbuild.c):
// a sector grid of fixed-point instances. At runtime:
//  - a window of sectors around the player is kept in RAM (instances only),
//  - map models (gta3.dspk DMDL) are compiled into GX display lists on
//    demand, nearest wanted first, inside a per-frame time budget, and evicted
//    LRU (budget::WORLD_LIST_BYTES / WORLD_MODEL_SLOTS),
//  - their textures are read into RAM, uploaded right after the vblank
//    (world::vblank) and shared per (txd, name) with refcounts + LRU
//    (budget::WORLD_TEX_VRAM),
//  - draw() culls by draw distance / view frustum, draws near -> far and stops
//    at the per-frame polygon budget.
namespace world {

struct DrawView {
	float eyeX, eyeY, eyeZ;      // camera, SA world
	float yaw, pitch;            // renderer chase camera (yaw 0 = north, pitch > 0 looks down)
	float originX, originY, originZ; // SA point that maps to the GL origin (player-local space)
	int pedReserve;
	float tanHalfX = 0.7698f;
	uint16_t worldLight = 0x7FFF;
};

// An instance in the active sector window. The NDS reader retains fixed-point
// positions and converts rotation rows to GL axes (SA x,y,z -> GL x,z,-y).
struct Instance {
	int32_t pos[3];           // SA, 20.12
	int16_t m[9];             // GL basis rows right/forward/up, 4.12
	uint16_t model;
	uint16_t lodSwitch, linkedModel;
	uint16_t area;
	uint16_t ipl;
};

// Loaded sector window, for game/collision (instances stay valid until the
// next world::update).
struct SectorView {
	const Instance* inst;
	int count;
	int32_t c[3], reach;      // bounding sphere (render radii), 1/16 m
	uint16_t object = 0;      // SCM handle for a single script prop
#ifndef ARM9
	const uint16_t* onlineSlots = nullptr; // 1-based SA:MP scene slots
	const bool* noCamera = nullptr; // optional per-instance SA:MP flags
#endif
};
bool scriptModelDefined(int model);
bool scriptModelAvailable(int model, bool resident);
int pinModel(int model);
void unpinModel(int index);
int pinnedState(int index); // failed -1, pending 0, ready 1
bool scriptBounds(int model, float* box);
int scriptModel(int model);
void setIpl(const char* name, bool enable, bool discreet);
#ifdef SANOPENDREAS_SCMIPLTEST
int debugIplCount(int mask);
#endif
void resetIpls();
bool editBuilding(float x,float y,float z,float radius,int from,int value,bool swap);
int mapObjectState(int model,float x,float y,float z,float best,bool smashedOnly,int state);
#ifdef SANOPENDREAS_PROPTEST
bool loosePropMoved();
#endif
void stepProps(unsigned steps);
bool uproot(const col::Near&, roadprops::Impact&, int dx, int dy, int dz);
bool collisionEnabled(const Instance& in);
// Q3 lamp centres, matching the road graph. No streamed pointers escape.
struct RoadLight { int16_t x,y,z; uint8_t eastWest,visible; };
int roadLights(RoadLight* lights,int capacity,float x,float y,float z);
bool nearbyGates(float x, float y, float z, Instance (&out)[2]);
int streetFurniture(int model,int task,float x,float y,float z,float radius,Instance& out);
int nearbyMapShop(float x, float y, float z, Instance& out, const scm::WorldEvents& events);
void syncObjects();
#ifdef SANOPENDREAS_SCMOBJECTTEST
bool objectReady(int h);
#endif
int sectors(SectorView* out, int max);
bool sectorsPending();        // the window around the player is still loading sectors
bool nearSectorsPending();    // ... one of the 3x3 sectors around the player (>= 25 m of it)
int numModels();
// Detail filtering is visual and physical: invisible props must not block CJ.
uint8_t detailFilter();
bool detailVisible(int model);

struct Stats {
#ifdef SANOPENDREAS_ASMTEST
	uint16_t missing, missingNear;
	uint32_t predicted, predictedUsed, predictedReady, predictedBytes;
#endif
	uint16_t sectors, instances;    // loaded window
	uint16_t candidates, drawn;     // in range / submitted last frame
	uint16_t culledFrustum, culledBudget;
	uint16_t hiddenWires, hiddenClutter, hiddenPoles; // filtered instances in the camera's sector window
	uint16_t modelsReady, modelsLoading;
	uint16_t textures, texFailed;
	uint32_t listBytes, texVram;
	uint32_t loads, uploads, reloads, evictions;        // totals since boot
	uint32_t budgetPops;
	uint16_t polysBefore, polysAfter; // hardware polygon count around draw()
	uint32_t updateUs, drawUs, scanUs; // scanUs is part of drawUs
#ifdef SANOPENDREAS_DEBUG
	uint32_t sectorUs, modelReadUs, modelSeekUs, modelDataUs, modelParseUs, texReadUs, texSeekUs, texDataUs;
	uint32_t compileUs, startUs, uploadUs;
	uint32_t bakedLists, bakedRejected;
	uint16_t compileFailModel, compileFailReason;
	uint32_t compileFailBytes;
#endif
};

// Open the world before reserving collision memory. Then stream nearby models.
bool openIndex();
bool initStep();
bool ready();
void resetForNewGame();
// Sector window + model streaming (time-boxed). Once per in-game frame.
// x/y center the sector window. The separate lead vector (metres) biases model requests.
void requestScene(float x, float y, float heading);
void requestCollision(float x, float y);
bool entityCollisionModel(uint16_t model);
bool entityCollisionPending(float x, float y, float z, uint16_t& ticket);
void loadScene(float x, float y, float z, float heading = 0, bool directional = false);
uint32_t loadingScene();
void cancelScene(uint32_t ticket);
void resetRequests();
bool update(float x, float y, float leadX = 0, float leadY = 0, bool automatic = true);
void finishFrame(); // optional GX work before the next VBlank
void setArea(int area);
int area();
bool preloadAreaStep(float x, float y, float z, bool prioritizeExit = false, bool requireNearby = false);
void setExitFloor(uint16_t model);
bool animateDoorNear(float x, float y, float z, float angle);
bool doorTarget(float& x, float& y);
void clearDoorAnimation();
// Texture uploads; call right after the vblank (VRAM is free for ~20 lines).
void vblank();
// Inside renderer::draw with the view matrix loaded (player-local space).
void draw(const DrawView& v);
// Drops every display list and world texture (the pause menu needs the
// VRAM); streaming rebuilds them when drawing resumes, with a raised
// budget for the first 90 frames.
void suspend();
// Frees the least recently used unreferenced map texture (vehicles ask when
// VRAM is full). False when nothing can go.
bool evictTexture();
// Reclaim stale map slots within this frame's read budget. Critical
// requests (e.g. collision directly under the player) may evict visible models.
// True if anything was freed.
bool releaseRam(uint32_t bytes, bool critical = false, bool entity = false);
const Stats& stats();

}
