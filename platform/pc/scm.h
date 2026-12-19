#pragma once

namespace scm { class Vm; struct WorldRules; }

namespace scm { struct Inventory; struct CameraView; }
namespace pc_scm {
bool jumpActive();
const char* jumpNotice();
void sampleStunt(bool driver);
void onlineLinks(bool entering);
int mountedCar(int actor=1);
void limitMountedAim(int actor,float& yaw,float& pitch);
void releaseActor(int actor);
void towVehicles(const int* parents);
void applyGear(const scm::Inventory& gear,bool reset);
void applyHit(int& hp,int& armour,int damage);
void setPlayerArmour(int value);
void placePlayer(float x,float y,float z,float degrees,int health);
scm::Vm& runtime();
const scm::WorldRules& rules();
bool controlEnabled();
bool cameraView(scm::CameraView& view);
}
