#pragma once
#include "platform/pc/online_world.h"
#include "platform/vita/world_pack.h"
#include "platform/vita/runtime.h"
#include <citro3d.h>
#include "platform/pc/game_state_bridge.h"
namespace ctr {
bool init();
bool initEntities();
void closeEntities();
void resetEntities(const C3D_Mtx &, const C3D_Mtx &, int);
void shutdown();
void begin(const vita::Camera &camera, const pc_environment *env, float scriptedHeight=0,float roll=0);
void sky(const vita::Camera &camera, const pc_environment &env);
void endFog();
bool upload(C3D_Tex &texture, unsigned w, unsigned h, const unsigned char *pixels);
void bindWorldTexture(C3D_Tex* texture);
C3D_Tex* entityTexture(unsigned id);
void draw(const float *matrix, const unsigned char *mesh, unsigned size, C3D_Tex *(*texture)(unsigned),
          const unsigned char *light, const float *pose,const mp_placement* obj,int layer);
void signal(int id, const float *matrix);
} // namespace ctr
