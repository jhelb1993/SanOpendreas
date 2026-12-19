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
    int unit,wait,stuck;
    bool chasing;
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
extern bool ready,detained;
bool plan(pc_car::Car& spawn);
void assign(Patrol& patrol,int handle);
bool dispatch(const pc_car::Car& spawn);
bool callFoot(float x,float y,float z);
void dismount(int actor,int unit);
bool arrestPlayer();
bool wanted();
bool nearby();
void release();
bool banner();
int create(float x,float y,float z);
void tick();
void draw(const unsigned char light[3]);
void standDown();
void reset();
}
