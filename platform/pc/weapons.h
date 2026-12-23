#pragma once
#include "platform/pc/pedestrians.h"

namespace pc_car { struct Car; }
namespace pc_weapons {
bool traceVehicle(const pc_car::Car&,const float* origin,const float* direction,bool occupant,float& range,unsigned& piece);
// Negative pitch looks up. Leave some clearance from the vertical pole.
constexpr float FootPitchMin=-1.3962634f;    // 80 degrees
constexpr float DriveByPitchMin=-1.0471976f; // 60 degrees
int scriptRay(const float* from,const float* to,int vehicle,float* end,unsigned& object);
original_world& multiplayerAssets();
bool hasProp(unsigned special);
void drawProp(unsigned special,const anim::Skeleton& rig,const s32* world);
scm::Inventory* inventory(int handle);
void changed(int handle,int type,bool replaced=false);
// CPed::AttachPedToEntity borrows a weapon until detach.
struct MountGear {
    int actor,weapon,previous,slotType,ammo,rounds,parked;
    float pitch;
    void equipFor(int h,int type,float limit);
    void restore();
};
int parkedAmmo(int handle,int type);
void activate(int handle,int type);
void setAmmo(int handle,int type,int count);
void remove(int handle,int type);
int target(unsigned* object=nullptr);
int networkTarget();
int cameraTrace(const float eye[3],float yaw,float pitch,float& depth,int ownCar);
bool engage(pc_ped::State& actor,int handle,float distance,int victim=1);
int magazine(int type);
int remoteRange(int type,unsigned& intervalMs);
bool twin(int type,const pc_ped::State* actor=nullptr);
bool shootAt(pc_ped::State& actor,int h,int target,float x,float y,float z,bool fire,int rate=0);
bool shielded(float x,float y,float z,float tx,float ty,float tz,int car,int actor);
bool driveClipReady(float yaw,bool right);
void npcPose(const pc_ped::State& actor,const anim::Skeleton& rig,anim::Local* locals);
void npcHand(const pc_ped::State& actor,const anim::Skeleton& rig,const s32* world);
void network(bool enter);
void reset(bool newGame);
bool loadStep(original_world& world);
void close();
bool armed();
bool driving();
void vehicleTick(const pc_world_view& camera,const pc_actions& input,int steps);
bool aiming();
unsigned onlineSkill(int type);
float targetRange(int type,unsigned tier);
unsigned skillTier(int type,unsigned level);
unsigned shotTicks(int type,unsigned tier,bool duck);
float aimRate();
float gunStrideSpeed(int motion);
bool rolling();
bool rollDelta(int motion,int frame,float& side,float& forward);
float travelOffset();
float aimBlend();
pc_ped::State::Barrel localBarrel();
void spinBarrel(pc_ped::State::Barrel& barrel,bool active,float dt);
float advanceAim(float weight,float seconds,bool aim,bool fired);
const char* name();
const char* weaponLabel(int type);
bool reloading();
float shotPitch();
float shotYaw();
int shotAge();
void beginFrame(const pc_actions& input,float dt);
void tick(const pc_actions& input,float& yaw,float& pitch);
void aimEye(float yaw,float pitch,float eye[3]);
float reticleOffset(const pc_world_view& view,float height,float* vertical=nullptr);
void drop(const pc_ped::State& owner);
void drawDrops();
void drawGrenade();
void drawCharge();
void pose(const anim::Skeleton& rig,anim::Local** poses,int count);
void hand(const anim::Skeleton& rig,const s32* world);
void pickup(int type,int count);
}
