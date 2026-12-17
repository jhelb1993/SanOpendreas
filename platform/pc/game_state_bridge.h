#pragma once

#include "engine/clock.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    unsigned char top[3], horizon[3], light[3];
    float fog_start, fog_end;
} pc_environment;

void pc_environment_init(float x, float y);
void pc_environment_update(const sa_clock *time, float fraction, float x, float y, float z,
                           float range, pc_environment *out);
void pc_game_load_text(void);
const char* pc_game_zone(float x, float y);

#ifdef __cplusplus
}
#endif
