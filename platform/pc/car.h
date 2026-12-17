#pragma once
#include <math.h>
#include "game/scm_rules.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/vehparse.h"
}

namespace pc_car {
constexpr int Greenwood=492;
constexpr int Capacity=12,ModelCount=4;
enum class Stage { Free, Approach, Open, Pull, Enter, Shut, Shuffle, Leave, Close };
enum Damage : unsigned {
    Front=1,Rear=2,Hood=4,Trunk=8,Glass=16,LeftFront=32,LeftRear=64,RightFront=128,RightRear=256,
    WingLF=512,WingRF=1024,WingLR=2048,WingRR=4096
};
// SCM indices, independent of DFF frame order.
constexpr unsigned Doors[]={Hood,Trunk,LeftFront,RightFront,LeftRear,RightRear};
constexpr unsigned Panels[]={WingLF,WingRF,WingLR,WingRR,Glass,Front,Rear};
struct Car {
    bool exists,occupied,traffic;
    bool heavy,noCollision;
    float collisionScale() const { return heavy ? .5f : 1.f; }
    // Permanent inward displacement in centimetres, indexed by Damage bit.
    uint8_t dents[13]{};
    uint8_t& dent(unsigned bit) { return dents[__builtin_ctz(bit)]; }
    uint8_t dent(unsigned bit) const { return dents[__builtin_ctz(bit)]; }
    int type,paint;
    int driverSkin=-1;
    int health=1000;
    unsigned damaged,missing;
    uint8_t burst,freeDoors;
    bool playerDamage;
    unsigned burnTicks,wreckTicks;
    Stage stage;
    int side;
    float doors[6];
    float& entryDoor() { return doors[side>0 ? 3 : 2]; }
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
        return health>0 && !mods.engineBroken &&
               (ignition==Ignition::On || (ignition==Ignition::Auto && (occupied || traffic)));
    }
    float engineRatio,rawSteer;
    float tyreTemperature=1;
    uint8_t sliding,spinning,locked;
    float wheelSpin[4],wheelRate[4];
    scm::CarMods mods{};
    int gear=1;
    uint8_t surface[4];
    unsigned coast;
    int mission,style;
    float cruise;
    float aiTraction=1;
    uint16_t rules;
    float x,y,z,heading,speed,steer,spin,pitch,roll;
};
struct Gear { float down,up,accel; };
int skidSurface(uint8_t surface);
float tyreGrip(uint8_t surface,float wet,unsigned flags=0);
bool sandSurface(uint8_t surface);
float sandSink(uint8_t surface,float radius,float speed,float wet,unsigned flags);
void softGroundResistance(Car& car,float wet);
void updateBalance(Car& car,int steer);
struct Model {
    dff_body body;
    Gear gears[7];
    float wheel[4][3];
    vehparse_ide_entry ide;
    vehparse_handling_entry handling;
    float rideHeight,wheelbase,seat[3],roofZ;
};
extern Car cars[Capacity];
extern int selected;
inline Car& current() { return cars[selected]; }
const Model& modelFor(int type);
bool loadRoads(original_world& world);
void clearRoads();
void trafficStep(bool lowEnd);
bool contact(const Car& candidate,Car& moving);
void repair(Car& car);
void setDoor(Car& car,int index,float ratio);
void detachPart(const Car& car,unsigned bit);
void stepDebris();
bool burning(const Car& car);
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
bool overlaps(const Car& candidate,const Car& ignore);
bool settle(Car& car);
bool trafficSuspension(Car& next,const Car& previous);
int load(original_world& world);
void unload();
void draw(const unsigned char light[3]);
bool startScript(pc_world_view& view,float x,float y,float z);
void updateScript(unsigned ms);
bool wasted();
void advanceDeath(pc_world_view& view,unsigned ms);
bool deathBanner();
void stopScript();
void separate(float& x,float& y,float z);
bool exitCar();
void doorPoint(const Car& car,float (&at)[3]);
}
