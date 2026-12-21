#pragma once
#include "tools/portable/gamefiles.h"
#ifdef __cplusplus
extern "C" {
#endif
void pc_sky_open(gamefiles* files);
void pc_sky_close(void);
void pc_sky_draw(float yaw,float pitch,float halfHeight,float aspect,int low,float roll);
void pc_weather_overlay(float yaw,float aspect,int low);
#ifdef __cplusplus
}
#endif
