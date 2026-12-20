#pragma once
namespace pc_heavy {
constexpr bool handles(int type) { return (type>=35 && type<=37) || type==39 || type==40; }
// Actor handles follow the PC SCM host (1 local, 1001 + network ID online).
void fire(int actor,int type,const float* origin,float yaw,float pitch,unsigned ageMs=0);
// Read-only trajectory probe for the Linux multiplayer test.
bool sample(int actor,float* xyz,int& type,int& life);
void detonate(int actor);
void vehicleBlast(int car);
void blast(float x,float y,float z,bool sound,int type=-1,float radius=0,bool server=false);
void update(float seconds);
void clear(int actor=0);
// Hit kind follows BulletSync: 0 map/miss, 1 character, 2 vehicle, 3/4 object.
void shot(int weapon,const float* from,const float* to,unsigned kind,bool eject=true);
unsigned activeShots();
void draw();
}
