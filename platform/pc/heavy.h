#pragma once
namespace pc_heavy {
constexpr bool handles(int type) { return (type>=35 && type<=37) || type==39 || type==40; }
// Actor handles follow the PC SCM host (1 local, 1001 + network ID online).
void fire(int actor,int type,const float* origin,float yaw,float pitch);
void detonate(int actor);
void blast(float x,float y,float z,bool sound,int type=-1,float radius=0,bool server=false);
void update(float seconds);
void clear(int actor=0);
void draw();
}
