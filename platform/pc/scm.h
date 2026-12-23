#pragma once
#include "game/entity_limits.h"

namespace scm { struct Clothes; }
bool pc_actor_dress_step();
void pc_actor_outfit(const scm::Clothes& clothes);
unsigned pc_actor_texture_key(unsigned slot);
namespace scm { class Vm; struct WorldRules; }
namespace pc_car { struct Car; }

namespace scm { struct Inventory; struct CameraView; struct ObjectPose; }
namespace pc_scm {
void requestCampaign(bool enabled);
void playerLook(float& yaw,float& pitch);
bool jumpActive();
int remoteCar();
void remoteWreck(int handle);
bool targetPoint(int h,float* xyz);
bool cutsceneInput(bool down);
const char* cutsceneCaption();
bool cutscenePlaying();
int cutsceneTrack();
bool startingStory();
bool prologuePose(float* origin,int& time,int* fraction=nullptr);
void loadCastMember(const char* scene,const char* model,const char* clip);
void closeCast();
const char* hudNotice();
void sampleStunt(bool driver);
float bikeSkill();
bool groundZ(float x,float y,float z,float& floor);
bool supportPose(int handle,scm::ObjectPose& pose);
bool coupledRail(const pc_car::Car& first,const pc_car::Car& second);
void blastObjects(float x,float y,float z,float radius,float force,bool byPlayer);
void clearObjectSupport(int handle=0);
void onlineLinks(bool entering);
int mountedCar(int actor=1);
void limitMountedAim(int actor,float& yaw,float& pitch);
void releaseActor(int actor);
void towVehicles(const int* parents,entity_limits::VehicleMask synced=0);
void applyGear(const scm::Inventory& gear,bool reset);
void applyHit(float& hp,float& armour,int damage);
void setPlayerArmour(float value);
void placePlayer(float x,float y,float z,float degrees,float health);
scm::Vm& runtime();
unsigned markerTimeMs();
const scm::WorldRules& rules();
bool controlEnabled();
bool cameraView(scm::CameraView& view);
}
