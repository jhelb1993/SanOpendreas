#pragma once
#include "game/anim.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/pedparse.h"
}

namespace pc_ped {
constexpr int Civilians=32, GangCount=8, GangSkins=3;
constexpr int Models=Civilians+GangCount*GangSkins+1, Capacity=15;
enum Motion { Walk, Chat, Run, Idle, Pulled, Rise, Seated, Hurt, Counter, Down, MotionCount };
struct State {
    int model;
    float x,y,z,heading,speed;
    Motion motion;
    int health=100, cash=0, armour=0, maxHealth=0;
    uint16_t rules=0;
};
const State* lookup(int handle);
void tick(bool lowEnd);
int actorType(int handle);
void alertGang(int handle);
int target(float heading,float range);
void strike(float heading,int damage);
void addArmour(int handle,int amount);
void setCash(int handle,int amount);
void scriptWallet(int handle,int amount);
void drawCash();
void setHealth(int handle,int hp);
void setRules(int handle,uint16_t mask,uint16_t bits);
void setMaxHealth(int handle,int hp);
void respond(int handle,bool fight,int milliseconds);
void scriptHit(int handle,int damage,bool retaliate);
void playerHit();
int chooseSkin();
bool drawDriver(int id,const unsigned char light[3]);
void pullDriver(int id,float x,float y,float z,float heading);
void seated(int slot,const unsigned char light[3]);
void separate(float& x,float& y,float z);
bool loadModel(original_world& world,int slot,const pedparse_ide_entry& def);
void releaseModels();
void animate(int slot,Motion motion,anim::Player& playback,bool restart);
void render(int slot,const State& state,anim::Player& playback,const unsigned char light[3]);
}
