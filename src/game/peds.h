#pragma once

#include "game/scm_rules.h"
#include <stdint.h>

// Random peds: CPopulation (AddToPopulation / ManagePed / RemovePed), CPopCycle
// (popcycle.dat densities per zone type and time, zone gang strengths), the
// ped streaming part of CStreaming (a few ped models resident, swapped for the
// zone's groups), CPed + the tasks a street ped runs, reduced to a state
// machine per ped:
//   CTaskComplexWanderStandard   follow the ped path graph (nodes*.dat) with a lane offset, pauses
//   CTaskComplexAvoidOtherPed    side-step peds / CJ in the way
//   CTaskComplexSmartFleeEntity  run away from a threat (gun shots, being hit, aimed at)
//   CTaskComplexKillPedOnFoot    melee (FightA_*) or shoot (gang weapons, cops) at CJ or a rival gang ped
//   CTaskSimpleHitHead/Front/..  HIT_* reactions, KO_* knock-downs + getup, death (KO_shot_* / KO_skid_*)
//   CTaskComplexEvasiveDive      jump out of the way of a car (EV_dive / EV_step)
//   CTaskSimpleDuck / HandsUp    DUCK_cower / handsup
// Relationships follow ped.dat (gangs hate other gangs) + the new-game script
// (Grove likes CJ, Ballas / Vagos initially dislike him), cops go for CJ while he is wanted.
// Dead peds drop their money (walk over the body) and stay ~30 s.
// Pool of budget::MAX_PEDS; animation per ped (game/pedanim), meshes shared
// per model (game/pedmodel); poses are evaluated only for drawn peds, less
// often far away.
namespace scriptanim { struct Track; }
namespace scm { struct FireRegion; struct Attitudes; enum class Reaction : uint8_t; struct Animation; }

namespace veh { struct Vehicle; }

namespace peds {
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMEVENTTEST)
unsigned debugCrime();
#endif
bool inDrivingLane(const veh::Vehicle& car);

constexpr int MAX = 12;   // mem::budget::MAX_PEDS

enum Task : uint8_t {
	TASK_WANDER, TASK_STAND, TASK_FOLLOW, TASK_FLEE, TASK_ATTACK, TASK_HIT, TASK_FALL, TASK_GETUP,
	TASK_DIVE, TASK_COWER, TASK_HANDSUP, TASK_DEAD, TASK_JUMP, TASK_COUNT
};
const char* taskName(int t);

// Public view (debug UI / tests).
struct Info {
	bool used;
	uint8_t task, pedType;
	int16_t modelId;
	float x, y, z, heading, health;
	int8_t target;   // -2 CJ, -1 none, else ped
};
bool gangOpposition(int gang,float x,float y);
bool canRunBrain(int i);
bool info(int i, Info& out);
bool visible(float x, float y, float z, float radius);

// Reserve the pool after peddata loads. Once collision is ready, initStep
// streams the first models and runs CPopulation::GeneratePedsAtStartOfGame.
void init();
bool initStep();
// Once per in-game frame after player::update (dt60 = elapsed 1/60 s ticks).
void refreshPopulation();
void update(int dt60);
// Inside renderer::draw after the vehicles (view matrix loaded, player-local
// GL space with `origin` at the GL origin).
struct View { float originX, originY, originZ; float eyeX, eyeY, eyeZ, yaw, pitch; };
// Prepared and consumed in the same frame, on either side of world::draw.
struct Visible {
	struct Entry { int index; float distanceSquared; };
	Entry peds[MAX];
	int count, drivers[2], driverCount;
};
int reservePolys(const View& v, Visible& visible);
void draw(const View& v, const Visible& visible);
void vblank();            // ped model texture uploads

// --- interactions (the player / vehicles call these) ---
// CTaskSimpleFight::FightHitPed: the strike of melee.dat move `move`
// (melee::Move) from (x, y, z) facing `heading` reaches `range` m. Standing
// moves only find standing peds, MOVE_GROUND only peds on the floor. True if a
// ped took it.
bool meleeHit(float x, float y, float z, float heading, float range, int weaponType, int move, int style);
// Limit forward root motion before a punch can cross the victim.
float meleeAdvance(float x, float y, float z, float fx, float fy, float step);
// A ped lying on the floor in front (CTaskSimpleFight::FindTargetOnGround).
bool downedInFront(float x, float y, float z, float heading, float range);
// CWeapon::DoBulletImpact on peds: the first ped crossed by a -> b takes the
// shot; b is moved to the hit. True on a hit.
bool bulletHit(const float a[3], float b[3], int weaponType);
bool inVehicle(int idx,int vehicle);
void scriptImpact(int idx,int amount,const float* origin);
// CEventGunShot: peds around (x, y) hear CJ fire.
void gunShot(float x, float y, float z);
// CExplosion::AddExplosion on peds: thrown and hurt within radius.
void explosion(float x, float y, float z, float radius, float damage, bool byPlayer = false, bool fire = false, int sourceCar = -1);
// Auto-aim lock-on: finds closest live ped within cone in front of CJ; returns ped index or -1.
int findLockTarget(float x, float y, float z, float heading, bool fists,
                   float& tx, float& ty, float& tz, float& hpRatio, int previousPed);
// Ped vs vehicle bodies, called by peds::update (veh::pushPed per ped).
// CJ on foot vs the peds: pushes (x, y) out of them. True if touched.
bool pushPlayer(float& x, float& y, float z, float r);
// CWanted::WorkOutPolicePresence: a live cop within r m.
void deployOfficer(float x, float y, float z);
bool patientNear(float x,float y,float z,float radius,float* pos,int* slot=nullptr);
void requestResponder(int vehicleModel);
bool deployResponder(int vehicleModel,float x,float y,float z,float tx,float ty);
bool dispatchOfficer(float x,float y,float tx,float ty);
bool copNear(float x, float y, float r);

// --- debug ---
int count();
bool trafficSeatAvailable();
void fleeTrafficCar(int idx,float x,float y);
int spawnNear(float x, float y, float z, int modelId = -1);   // a random / given model on the nearest path
// Script-owned 3D mission NPCs (pinned against random despawn)
int spawnScriptPed(int modelId, float x, float y, float z);
void clearAmbientSphere(const scm::FireRegion& region);
void clearAmbientArea(const float* lo, const float* hi);
void removeScriptPed(int idx, bool releaseOnly = false);
constexpr int DRIVER_SEAT = 3; // internal, outside the three SCM passenger indices
enum class PassengerStage : uint8_t { None, Walk, Open, GetIn, CloseIn, Seated, GetOut, CloseOut, Shuffle };
PassengerStage stepPassenger(int idx, int vehicle, int seat, PassengerStage stage, int dt, int mode = 0);
void setScriptPassenger(int idx, int vehicle, int seat);
int spawnReadyScriptPed(int modelId, float x, float y, float z);
bool getScriptPed(int idx, float& x, float& y, float& z, float& heading, float& health);
void setScriptPedPos(int idx, float x, float y, float z);
void escapeWater(int idx);
bool swimming(int idx);
void resetScriptMotion(int idx);
void setScriptPedHeading(int idx, float heading);
void setScriptPedHealth(int idx, float hp);
void setScriptPedWeapon(int idx, int weaponType);
scriptanim::Track* scriptTrack(int idx);
void stopScriptFace(int idx);
void rollFromCar(int idx,const veh::Vehicle& car,bool left);
void scriptRecover(int idx, int op, bool front, int ticks);
int recoveryTask(int idx);
void scriptJump(int idx);
bool jumping(int idx);
bool inAir(int idx);
void scriptDie(int idx, bool immediate);
void setHeadAngles(int idx, int16_t yaw, int16_t pitch);
bool playScriptAnimation(int idx, const scm::Animation& request);
void setScriptAnimGroup(int idx, int group);
bool freePopulationModel();
void refreshAcquaintances(int idx);
void bindScriptActor(int idx, int type, const scm::Attitudes* attitudes, scm::ActorState* state, bool recruited = false);
void setScriptArea(int idx, int area);
void setGroupArea(int idx, int area, float x, float y, float z);
void setGroupLeader(int idx, int leader, int slot, bool wait, bool singleFile);
bool canBoardWithGroup(int idx, const float pos[3]);
int nearbyRecruit();
void defendPlayer(int attacker);
void setScannerMask(int idx, uint8_t blocked);
void setScriptRules(int idx, scm::EntityRules rules);
int scriptEvent(int idx);
void hearFootstep(float radius);
void setScriptReaction(int idx, int decision, scm::Reaction reaction);
void retargetScriptPed(int idx,float x,float y,float z,int mode,float radius);
void setScriptPedGoal(int idx, float x, float y, float z, int mode, bool path, float radius = .4f);
void freezeScriptPed(int idx, bool frozen);
void mountScriptPed(int idx, bool attached);
void scriptFlee(int idx, float x, float y, bool smart);
void holdScriptPosition(int idx, bool hold);
void setScriptMoney(int idx, uint16_t amount);
void setScriptStay(int idx, bool stay);
void scriptWander(int idx);
float scriptSpeed(int idx);
float scriptLift(int idx);
void scriptVelocity(int idx,float* out);
void setScriptVelocity(int idx,const float* velocity);
bool scriptStopped(int idx);
bool prepareEscapeAim(int idx);
bool playingClip(int idx, const char* name);
float clipPhase(int idx, const char* name);
bool scriptWandering(int idx);
bool scriptAttacking(int idx);
bool scriptWalking(int idx);
bool shooting(int idx);
bool scriptAim(int idx, float x, float y, float z, bool fire, int target=-1,
               bool* hit=nullptr,int delay=0,bool crouch=false);
void setScriptPedAttackPlayer(int idx);
void clearScriptPedTasks(int idx, int ticks = 300);
#ifdef SANOPENDREAS_PREDICTTEST
extern unsigned draggedDraws;
#endif
// Ambient traffic needs a new pedestrian. Scripted drivers keep their actor.
void carjackEject(const veh::Vehicle& car, bool low, bool isCop, bool byPlayer);
void pullFromSeat(int idx, const veh::Vehicle& car, bool low);
#if defined(SANOPENDREAS_DEBUG) && defined(SANOPENDREAS_SCMPAIRTEST)
bool debugEncounter(bool start);
unsigned debugFriends(int stealth);
#endif
void removeAll();
void suspendForCutscene();
void suspendForShop();
void debugPlace(int i, float x, float y, float z, float heading);   // headless tests
void debugAttackPlayer(int i);
struct Stats {
	uint16_t live, drawn, posed, polys, spawned, removed, models, wanted;
	uint16_t drivers, passengers;
	uint16_t maxPeds, civ, gang, cops, dealers;
	uint8_t zoneType, weekend, slot;
#ifdef SANOPENDREAS_ASMTEST
	uint32_t modelUs, populationUs, spawnUs;
	uint16_t inView, readyInView;
#endif
	uint32_t updateUs, drawUs;
	uint32_t poseUs, taskUs, physUs;   // parts of drawUs / updateUs
	uint32_t posePeakUs;               // slowest single pose evaluation so far
	uint32_t poseTotalUs, poseCount;   // all evaluations so far (average)
};
const Stats& stats();

}
