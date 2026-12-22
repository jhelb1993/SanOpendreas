#pragma once
#include "platform/pc/pedestrians.h"
#include "platform/pc/car.h"
#include "game/arrest.h"

namespace pc_police {
constexpr int Officer=pc_ped::Capacity+2, Skin=pc_ped::Models-1, Model=280;
constexpr int Cruiser=pc_car::ModelCount-1, Vehicle=596, Capacity=10;
// CWanted::UpdateWantedLevel keeps separate budgets for people and vehicles.
struct PursuitLimit { int officers,cars; };
constexpr PursuitLimit limits[]={{0,0},{1,1},{3,2},{4,2},{6,2},{8,3},{10,3}};
bool offCamera(float x,float y,float z,float radius);
struct Patrol {
    pc_ped::State cop;
    scm::Combat combat{};
    int unit,wait,stuck,slowTicks;
    bool chasing,standby;
    bool pursuing() const { return cop.model && cop.health>0 && !standby && (unit || chasing); }
    float approachX,approachY;
    int approachTicks;
    int passenger; // 0 driver, 1 front, 2 and 3 rear
    int skin() const;
    arrest::Hold hold;
    anim::Player pose;

    int actor() const;
    float distance() const;
    bool clear(float x,float y,float z) const;
    void motion(pc_ped::Motion m);
    void dismiss();
    void leave();
    void hurt(int hp);
    void advance();
};
extern Patrol patrols[Capacity];
inline Patrol* officer(int h) { return h>=Officer && h<Officer+Capacity ? &patrols[h-Officer] : nullptr; }
int driver(int car);
int partner(int car,int seat=0);
// Separate from the multiplayer cache: a saved offline car can outlive a join.
enum UnitType { Bike=pc_car::ModelCount+pc_car::Capacity, Enforcer, Rancher, Barracks, Rhino, Heli, End };
constexpr int vehicles[]={523,427,490,433,432,497};
constexpr bool groundUnit(int type) { return type==Cruiser || (type>=Bike && type<Heli); }
constexpr int uniform(int type) {
    return type==Bike ? 284 : type==Enforcer ? 285 : type==Rancher ? 286 :
           type==Barracks || type==Rhino ? 287 : Model;
}
void stream(original_world& world);
bool available(int type);
bool bikeShift();
int chooseUnit(int stars,unsigned roll);
int flights();
extern bool ready,detained;
bool plan(pc_car::Car& spawn);
bool scriptedUnit(float x,float y,float z,float tx,float ty,bool block);
void assign(Patrol& patrol,int handle);
bool dispatch(const pc_car::Car& spawn);
bool callFoot(float x,float y,float z);
void dismount(int actor,int unit);
bool arrestPlayer();
bool wanted();
bool nearby(float radius=18.f);
bool lawVehicle(int type);
void release();
bool banner();
int create(float x,float y,float z);
void tick();
void draw(const unsigned char light[3]);
void standDown();
void reset();
}
