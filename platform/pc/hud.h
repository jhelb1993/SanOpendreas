#pragma once
#include "platform/pc/world_view.h"
#ifdef __cplusplus
extern "C" {
#endif
int pc_hud_step(pc_world_view *view);
void pc_hud_draw(pc_world_view *view,int width,int height,float dt);
int pc_process_world(void);
int pc_phone_prompt(void);
void pc_draw_world_blips(const pc_world_view *view);
void pc_hud_map(float x,float y,float size);
void pc_hud_close(void);
#ifdef __cplusplus
}
#endif
