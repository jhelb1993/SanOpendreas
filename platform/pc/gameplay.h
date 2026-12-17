#pragma once
#include "platform/pc/input_bridge.h"
#include "platform/pc/world_view.h"

#ifdef __cplusplus
extern "C" {
#endif
// Start-up jobs return 0 while busy, 1 when ready and -1 on failure.
int pc_collision_step(original_world *world);
void pc_collision_close(void);
int pc_actor_step(void);
void pc_actor_close(void);
int pc_peds_step(pc_world_view *view);
void pc_peds_close(pc_world_view *view);
void pc_actor_draw(const unsigned char light[3]);
enum pc_motion { PC_IDLE, PC_WALK, PC_RUN, PC_SPRINT, PC_JUMP,
                 PC_TREAD, PC_BREAST, PC_CRAWL, PC_SEATED,
                 PC_OPEN_L, PC_OPEN_R, PC_PULL, PC_ENTER_L, PC_ENTER_R,
                 PC_SHUT_L, PC_SHUT_R, PC_SHUFFLE, PC_EXIT_L, PC_EXIT_R,
                 PC_CLOSE_L, PC_CLOSE_R, PC_FIGHT, PC_PUNCH1, PC_PUNCH2, PC_PUNCH3,
                 PC_HURT, PC_DOWN, PC_MOTION_COUNT };
float pc_actor_phase(void);
void pc_actor_tick(int movement, float seconds);
typedef struct {
    int handle, model, occupied_handle;
    float x, y, z, heading, speed;
    int health;
    float velocity[3];
} pc_vehicle_status;
pc_vehicle_status pc_vehicle_state(void);
pc_vehicle_status pc_vehicle_by_handle(int handle);
int pc_vehicle_step(pc_world_view *view);
void pc_vehicle_close(pc_world_view *view);
void pc_sound_level(int level);
void pc_sound_pause(int paused);
int pc_vehicle_near(void);
int pc_vehicle_busy(void);
void pc_play_move(pc_world_view *view, const pc_actions *input, uint32_t buttons, float turn, float look, float dt);
void pc_walk_camera(pc_world_view* view,float turn,float look,float dt);
void pc_walk_restart(pc_world_view* view,float x,float y,float z,float heading);
void pc_walk_resume(float x, float y, float z);
int pc_walk_spawn(pc_world_view *view);
void pc_walk_move(pc_world_view *view, const pc_actions *input, float turn, float look, float dt);
#ifdef __cplusplus
}
#endif
