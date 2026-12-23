#pragma once
#include "engine/input_bits.h"
#include "game/vehicle_handling.h"
#include "game/vehicle_interaction.h"
#include "game/entity_limits.h"
#include <math.h>
#include "game/scm_rules.h"
#include "game/scm_traffic.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/vehparse.h"
}

namespace col { struct Hit; }

namespace pc_car {
constexpr bool emergencyVehicle(unsigned model) {
    switch (model) {
    case 407: case 416: case 427: case 490: case 523: case 528:
    case 544: case 596: case 597: case 598: case 599: case 601: return true;
    default: return false;
    }
}
constexpr int Greenwood=492;
constexpr int Capacity=entity_limits::Vehicles,ModelCount=4;
using Stage=vehicle_action::Stage;
enum Damage : unsigned {
    Front=1,Rear=2,Hood=4,Trunk=8,Glass=16,LeftFront=32,LeftRear=64,RightFront=128,RightRear=256,
    WingLF=512,WingRF=1024,WingLR=2048,WingRR=4096
};
// SCM indices, independent of DFF frame order.
constexpr unsigned Doors[]={Hood,Trunk,LeftFront,RightFront,LeftRear,RightRear};
constexpr unsigned Panels[]={WingLF,WingRF,WingLR,WingRR,Glass,Front,Rear};
struct Car {
    struct {
        struct Hit { float point[3],normal[3]; int frame; };
        Hit hits[8]{};
        unsigned count{},next{},windows{};
        float sparkUntil{};
    } scars;
    bool exists,occupied,traffic;
    bool heavy,noCollision;
    uint8_t scriptBlock;
    uint16_t blockGeneration;
    scm::CarAccess access{};
    scm::CarLights lightControl{};
    bool siren{},alarm{},remoteDriver{},hornHeld{},brakeLights{};
    uint8_t brokenLights{},openWindows{};
    bool objective{};
    float alarmTime{};
    bool alarmHorn() const { return alarm && health && alarmTime>=.375f; }
    bool signal() const;
    bool headlights() const;
    float collisionScale() const { return heavy ? .5f : scm::EntityRules{rules}.collisionScale(); }
    // Permanent inward displacement in centimetres, indexed by Damage bit.
    uint8_t dents[13]{};
    uint8_t& dent(unsigned bit) { return dents[__builtin_ctz(bit)]; }
    uint8_t dent(unsigned bit) const { return dents[__builtin_ctz(bit)]; }
    int type,paint;
    int primaryColor=-1,secondaryColor=-1;
    int driverSkin=-1;
    float health=1000;
    float flooding{},rotorRPM{},scriptThrottle=-1;
    unsigned rotorCooldown{};
    float rotorLimit() const {
        return health>=650 ? 1.f : health<=250 ? 0.f : (health-250)/400.f;
    }
    unsigned damaged,missing;
    uint8_t burst,freeDoors;
    bool playerDamage;
    unsigned burnTicks,wreckTicks;
    Stage stage;
    int side;
    unsigned doorSeat;
    int entryTimeout=-1;
    unsigned shuffleTicks{};
    float doors[6];
    float& entryDoor();
    int flatCount() const { return (burst&1)+((burst>>1)&1)+((burst>>2)&1)+((burst>>3)&1); }
    float lateral,yawRate,power;
    float vertical,pitchRate,rollRate;
    float travel[4];
    uint8_t contacts,balanceTicks,rolloverThirds;
    float balanceZ;
    float upZ() const { return cosf(pitch)*cosf(roll); }
    bool supported;
    float groundZ;
    enum class Ignition : uint8_t { Auto, Off, On };
    Ignition ignition=Ignition::Auto;
    bool engineOn() const {
        return health>0 && flooding<.65f && !mods.engineBroken &&
               (ignition==Ignition::On || (ignition==Ignition::Auto && (occupied || traffic || remoteDriver || order.driver)));
    }
    float engineRatio,rawSteer,rearSteer;
    // CAutomobile::ProcessControlInputs, before speed limiting the front axle.
    void steerRear(unsigned flags,bool hand,float angle,float ticks) {
        if (!(flags&0x40)) rearSteer=0;
        else if (hand) rearSteer+=(-angle-rearSteer)*(1-powf(.1f,ticks));
        else rearSteer*=powf(.9f,ticks);
    }
    float wheelAngle(unsigned flags,bool front) const {
        if (flags&0x20) return front ? 0.f : -steer;
        return front ? steer : rearSteer;
    }
    float tyreTemperature=1;
    uint8_t sliding,spinning,locked;
    float wheelSpin[4],wheelRate[4];
    scm::CarMods mods{};
    int paintjob=-1;
    scm::Plate plate{};
    uint8_t extras{}; // 0506, bit 7 distinguishes an explicit empty selection.
    int16_t savedColours[2]{};
    bool boosting{},hydraulicHigh{},hydraulicHeld{};
    void applyUpgrade(int slot,int part) {
        if (mods.fitted[slot]==part) return;
        mods.fitted[slot]=part;
        if (slot==8) mods.boostTicks=part==10 ? 120 : part==9 ? 300 : part==11 ? 600 : 0;
        if (slot==9) { mods.lower(); hydraulicHigh=hydraulicHeld=false; }
    }
    int gear=1;
    uint8_t surface[4];
    unsigned coast;
    bool rearJump{}; // Manual bike exit and subsequent riderless coast.
    float riderDelay{}; // Send the impact to a network passenger before leaving.
    float knockOffSpeed{}; // Deferred until the vehicle contact solver finishes.
    // Lifetime follows the pool slot, including traffic and network reuse.
    bool missionOwned{}, frozen{}, playback{}, scriptedLift{}, released{}, noRespray{}, resprayed{};
    bool ignoreEntry{}, avoidTransitions{}, convoy{}, skipStreaming{};
    int area=-1, directDistance=24;
    float component{};
    scm::LanePolicy lane{};
    scm::TempDrive temporary{};
    scm::RouteRandom routeRandom{};
    bool scriptMotion{};
    uint8_t gearTravel{}; // CPlane, 90 simulation ticks from extended to retracted.
    bool held() const { return frozen || playback || scriptMotion; }
    bool inArea(int active) const { return area<0 || area==active; }
    struct ScriptDrive {
        int driver,target,opcode;
        float gap,x,y;
    } order{};
    void stopOrder();
    int mission,style;
    float cruise;
    float aiTraction=1;
    uint16_t rules;
    float x,y,z,heading,speed,steer,spin,pitch,roll;
};
using Gear=handling::Gear;
int skidSurface(uint8_t surface);
float tyreGrip(uint8_t surface,float wet,unsigned flags=0);
float bodyFriction(uint8_t surface);
float bodyFriction(uint8_t first,uint8_t second);
bool sandSurface(uint8_t surface);
float sandSink(uint8_t surface,float radius,float speed,float wet,unsigned flags);
void softGroundResistance(Car& car,float wet);
void updateBalance(Car& car,float steer);
struct Model {
    dff_body body;
    Gear gears[7];
    float wheel[4][3];
    vehparse_ide_entry ide;
    vehparse_handling_entry handling;
    float special[21]{};
    float rotorHub[3]{},rotorRadius{};
    int passengers() const;
    bool bus() const { return (handling.model_flags&2)!=0; }
    bool vanRear(unsigned seat) const { return handling.anim_group==13 && seat>=2; }
    float seatYaw(unsigned seat) const { return !vanRear(seat) ? 0.f : seat==2 ? -90.f : 90.f; }
    bool visibleSeat(unsigned seat) const { return !bus() || !seat; }
    int doorSide(unsigned place) const { return (bus() && place) || (place&1) ? 1 : -1; }
    int doorIndex(unsigned place,int side) const { return (place>=2 && !bus() ? 4 : 2)+(side>0); }
    bool bike() const { return ide.type==9 || ide.type==10; }
    bool train() const { return ide.type==6; }
    bool boat() const { return ide.type==5; }
    bool rotor() const { return ide.type==3 || ide.type==7; }
    bool plane() const { return ide.type==4 || ide.type==8; }
    bool specialized() const { return bike() || boat() || rotor() || plane(); }
    float rideHeight,wheelbase,seat[3],roofZ;
    float rearSeat[3];
    float lamps[2][3]{};
    bool hasRearSeat;
};
void specialStep(Car&,uint32_t held,float steer);
inline void specialStep(Car& car,uint32_t held) {
    specialStep(car,held,!!(held&SA_INPUT_LEFT)-!!(held&SA_INPUT_RIGHT));
}
void passengerImpact(Car&,const float* delta);
extern Car cars[Capacity];
extern int selected;
inline Car& current() { return cars[selected]; }
const Model& modelFor(int type);
void streamTraffic(original_world& world,bool lowEnd);
void loadedTraffic(scm::LoadedCarChoices& choices);
int chooseTrafficType(unsigned roll);
int trafficModelType(int id);
void streamTuning(original_world&);
bool upgradeReady(int part);
bool paintReady(int model,int job);
void streamOnline(original_world&,const int (&models)[Capacity],int priority);
int onlineType(int id);
void clearOnlineModels();
struct VehicleTextureStats { unsigned unique,references,readers; };
VehicleTextureStats vehicleTextureStats();
bool loadRoads(original_world& world);
void clearRoads();
void trafficStep(bool lowEnd);
bool closestRoad(float x,float y,float z,int rank,float* out);
bool recoverOnRoad(int slot,int nodes);
bool contact(const Car& candidate,Car& moving);
bool sweepContact(const Car& start,const Car& end,Car& moving,float fraction=1.f);
bool sweepWorldHull(const Car& start,const Car& end,col::Hit& hit);

void repair(Car& car);
void setDoor(Car& car,int index,float ratio);
void detachPart(const Car& car,unsigned bit);
void stepDebris();
void stepDamageVisuals();
void removePart(Car& car,unsigned bit,bool debris);
bool burning(const Car& car);
bool flashPhase();
void explode(Car& c);
void blastTurn(Car& c,const float* source,float radius,float strength,bool victim=false);
void stepDamage();
bool reportImpact(Car& victim,const Car* source,bool& visual);
void resetDamage(int slot);
void coastStep(Car& car);
void freeMotion(Car& car);
void applyAirResistance(Car& car);
void stepProps();
inline float vx(const Car& c) { return c.lateral*cosf(c.heading)-c.speed*sinf(c.heading); }
inline float vy(const Car& c) { return c.lateral*sinf(c.heading)+c.speed*cosf(c.heading); }
inline float magnitude(const Car& c) { return hypotf(c.speed,c.lateral); }
bool touching(const Car&,const Car&);
bool overlaps(const Car& candidate,const Car& ignore);
enum class WaterState { Dry, Touching, Drowning };
WaterState waterState(const Car& car);
bool settle(Car& car);
bool trafficSuspension(Car& next,const Car& previous);
int load(original_world& world);
void unload();
void draw(const unsigned char light[3]);
bool loadScriptVehicles(original_world& map);
struct RailPose {
    int track=-1;
    float distance{},sign=1,speed{};
    bool locate(const Car& c);
    void advance(float seconds);
    void place(Car& c,float offset) const;
};
bool startScript(pc_world_view& view,float x,float y,float z);
void updateScript(unsigned ms);
bool wasted();
void advanceDeath(pc_world_view& view,unsigned ms);
bool deathBanner();
void stopScript();
void separate(float& x,float& y,float z);
void separateWalker(float& x,float& y,float z,float oldX,float oldY,int deck,bool airborne);
int deckAt(float x,float y,float top,float& floor);
int surfCar();
void orbitCamera(pc_world_view& view);
void clearSurf(int handle);
void followDeck();
void deckOffset(int handle,float (&local)[3],float x,float y,float z);
// Unit direction, nearest distance in world units. Shares the physics frame.
// Local-space finite wheel cylinders. A null direction tests a synced hit point.
unsigned traceTyre(const Car&,const float* local,const float* direction,float& depth);
bool traceBody(const Car& car,const float* from,const float* direction,float& range);
void deckPoint(const Car& car,const float (&local)[3],float& x,float& y,float& z);
bool deckPoint(int handle,const float (&local)[3],float& x,float& y,float& z);
bool exitCar();
bool scriptBailout();
bool scriptWalk(pc_actions& input,float dt);
bool dragDriver(float x,float y,float z);
float effectTime();
void bulletMark(Car& c,const float* origin,const float* hit);
bool scriptBoard(int car,int place,int timeout,bool warp);
void scriptLeave(bool forced=false);
void cancelBoard();
void doorPoint(const Car& car,float (&at)[3]);
}
