#pragma once
#include "game/entity_limits.h"
#include "game/ped_reaction.h"
#include "game/scm_inventory.h"
#include "game/anim.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/pedparse.h"
}

namespace mp { struct HitPose; }
namespace scm { struct ObjectPose; enum class Reaction : uint8_t; struct Combat; struct AimOrder; }
namespace pc_ped {
constexpr int Civilians=32, GangCount=8, GangSkins=3;
constexpr int Models=Civilians+GangCount*GangSkins+1, Capacity=15;
enum Motion { Walk, Chat, Run, Idle, Pulled, Rise, Seated, Hurt, Counter, Down, Crouch, EnterLeft, EnterRight, ExitLeft, ExitRight, Shuffle, FallBack, FallFace, FloorHit, FloorFace, GetUp, GetUpFront, BladeIdle, Slash1, Slash2, Slash3, Windup, Throw, Stealth, Stabbed, KnifeDown, Jetpack, MotionCount };
struct State {
    int model;
    float x,y,z,heading,speed;
    Motion motion;
    int health=100, cash=0, armour=0, maxHealth=0;
    uint16_t rules=0;
    uint8_t gunSkill=0; // 081A or RPC 34 tier + 1, zero selects standard.
    scm::Inventory weapons{};
    bool fired=false, aiming=false;
    float aimPitch=0;
    float seatYaw=0;
    bool driveRight=false;
    int shotAge=-1;
    int gunType=0, rounds=0, delay=0;
    int car=0,seat=-1;
    bool duck=false;
    unsigned special=0;
    float jetFall=0;
    struct Launch { float x{},y{},z{}; bool active{}; } launch{};
    const anim::Local* prior=nullptr;
    int priorWeight=0;
    anim::Player* lowerBody=nullptr;
    float gunTravel=0;
    int area=0;
    bool frozen=false,skipCollision=false;
    bool stayOnBike=false,bikeFall=false,missionOwned=false;
    bool holdPosition=false;
    uint16_t entrance=0;
    peds::PedEvent event{};
    struct Look { float yaw{},pitch{}; } look{};
    int upperHit=0;
    int groundTicks=0;
    float footPitch=0,footRoll=0;
    bool prone() const { return motion>=FallBack && motion<=FloorFace; }
    bool recovering() const { return prone() || motion==GetUp || motion==GetUpFront; }
    struct Barrel { float angle{},speed{}; } barrel{};
    int reloadAge=-1;
    float aimBlend=0; // Visual only, independent of the network firing flags.
};
const State* lookup(int handle);
unsigned defencePercent(unsigned model);
State* scriptActor(int handle);
int createScript(int type,int model,float x,float y,float z);
void removeScript(int handle,bool release);
void streamScripts(original_world& world);
void tick(bool lowEnd);
bool jetStep(State& state,scm::Combat& combat,int slot,anim::Player& pose);
int actorType(int handle);
void forget(int handle);
scm::Combat* combatRules(int actor);
void duck(int actor,bool on);
void walkOrder(int h,int op,float x,float y,float z,int mode,int ms);
void setDecision(int h,int decision,scm::Reaction profile);
int decisionTask(int h,int source,int event);
void order(int actor,int op,const scm::AimOrder& aim);
bool ordered(int actor,int op);
int entryVehicle(int actor);
void cancel(int actor);
bool reserved(int car,int seat,int except=0);
void leaveSeat(int actor);
void shuffle(int actor,int seat);
void enterPassenger(int actor,int car,int timeout,int seat);
void board(int actor,int car,int seat);
int occupant(int car,int seat);
void dismount(int actor);
void drawPassengers(int car,const unsigned char light[3]);
void clearPassengers(int car);
void alertGang(int handle,int enemy=1);
void changeAttitude(int handle,int value,int to,bool clear);
bool gangOpposition(int gang);
bool waveMember(int handle);
void attack(int handle,int enemy,bool passive=false);
int target(float heading,float range);
int floorTarget(float heading);
void strike(float heading,int damage,bool knock=false,int stomp=0);
void fall(int h,bool front,int ms);
bool recoveryStep(State& s,int slot,anim::Player& pose);
void endRecovery(int h);
void addArmour(int handle,int amount);
void setCash(int handle,int amount);
void scriptWallet(int handle,int amount);
void drawCash();
void setHealth(int handle,int hp);
void setRules(int handle,uint16_t mask,uint16_t bits);
void setMaxHealth(int handle,int hp);
void respond(int handle,bool fight,int milliseconds);
void scriptHit(int handle,int damage,bool retaliate,int weapon=0,int attacker=1,bool knock=false,bool critical=false);
const mp::HitPose* shotPose(int handle);
bool sampleHitPose(int slot,const State& s,anim::Player& pose,mp::HitPose& body);
void playerHit();
int chooseSkin();
int loadedSkin(unsigned model);
#if defined(__3DS__)
constexpr int ExtraSkins=8;
#elif defined(__vita__)
constexpr int ExtraSkins=16;
#else
// One skin per visible participant, including the local player and server actors.
constexpr int ExtraSkins=1+entity_limits::Players+50;
#endif
constexpr int PlayerSkin=Models+ExtraSkins;
void requestSkins(original_world& world,const unsigned* models,unsigned count,unsigned pinned=1,
                  unsigned budget=ExtraSkins);
void clearSkins();
bool femaleSkin(unsigned model);
struct GaitClip { unsigned id; const char* name; anim::Clip clip; };
GaitClip gaitClip(unsigned skin,int motion);
bool gaitAnimation(unsigned id);
unsigned activeGaitId();
int cachedSkin(unsigned model);
int networkSkin(unsigned model,unsigned id);
void releaseModel(int slot);
bool sampleBone(int slot,anim::Player& pose,const State* state,int node,scm::ObjectPose& out);
bool playerBone(int node,scm::ObjectPose& out);
float actorAnimation(int handle,int op,const char* name);
bool actorBone(int handle,int node,scm::ObjectPose& out);
void snapshot(int slot,anim::Player& pose,anim::Local* out,anim::Player* legs=nullptr);
bool bindAnimation(int slot,anim::Player& pose,anim::Clip clip);
bool drawDriver(int id,const unsigned char light[3]);
bool canTakeDriverSeat(int car);
bool pullDriver(int id,float x,float y,float z,float heading);
void seated(int slot,const unsigned char light[3]);
void separate(float& x,float& y,float z);
bool loadModel(original_world& world,int slot,const pedparse_ide_entry& def);
void releaseModels();
float strideRate(const anim::Player& pose);
void animate(int slot,Motion motion,anim::Player& playback,bool restart);
void render(int slot,const State& state,anim::Player& playback,const unsigned char light[3]);
}
