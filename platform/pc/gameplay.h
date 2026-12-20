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
enum pc_motion { PC_IDLE, PC_WALK, PC_RUN, PC_SPRINT, PC_JUMP, PC_LAUNCH, PC_LAND,
                 PC_DUCK, PC_SNEAK, PC_DUCK_FWD, PC_DUCK_BACK, PC_GUN_BACK, PC_GUN_FWD, PC_GUN_LEFT, PC_GUN_RIGHT, PC_ROLL_LEFT, PC_ROLL_RIGHT,
                 PC_PULL_UP, PC_STAND_UP, PC_REACH, PC_VAULT, PC_CLIMB_FINISH,
                 PC_FALL, PC_PLANT, PC_COLLAPSE, PC_KNOCKDOWN, PC_GETUP, PC_ROLLOUT_L, PC_ROLLOUT_R, PC_GETUP_FRONT,
                 PC_TREAD, PC_BREAST, PC_CRAWL, PC_DIVE, PC_UNDER, PC_GLIDE, PC_SEATED,
                 PC_OPEN_L, PC_OPEN_R, PC_PULL, PC_ENTER_L, PC_ENTER_R,
                 PC_SHUT_L, PC_SHUT_R, PC_SHUFFLE, PC_EXIT_L, PC_EXIT_R,
                 PC_CLOSE_L, PC_CLOSE_R, PC_FIGHT, PC_PUNCH1, PC_PUNCH2, PC_PUNCH3,
                 PC_HURT, PC_DOWN, PC_KNIFE_IDLE, PC_KNIFE1, PC_KNIFE2, PC_KNIFE3,
                 PC_WINDUP, PC_THROW, PC_STEALTH, PC_STABBED, PC_KNIFE_DOWN, PC_JETPACK,
                 PC_STOMP, PC_SKYDIVE, PC_DIVE_ACCEL, PC_DIVE_LEFT, PC_DIVE_RIGHT, PC_PARA_OPEN, PC_PARA_FLOAT,
                 PC_PARA_BRAKE, PC_PARA_LEFT, PC_PARA_RIGHT, PC_PARA_LAND, PC_JACKED, PC_FALL_BACK, PC_MOTION_COUNT };
int pc_actor_motion(void);
float pc_actor_phase(void);
float pc_actor_query(int op,const char* name);
// Foot contacts during this tick (bit 0 left, bit 1 right).
unsigned pc_actor_tick(int movement, float seconds);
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
void pc_weapon_cycle(int direction);
void pc_weapon_reload(void);
void pc_weapon_toggle(void);
int pc_weapon_yolo(void);
float pc_weapon_zoom(void);
int pc_vehicle_near(void);
int pc_vehicle_busy(void);
void pc_play_move(pc_world_view *view, const pc_actions *input, uint32_t buttons, float turn, float look, float dt);
void pc_walk_camera(pc_world_view* view,float turn,float look,float dt);
void pc_walk_restart(pc_world_view* view,float x,float y,float z,float heading);
void pc_walk_rollout(float x,float y,float z,float initialSpeed,int elapsed,int shiftTicks);
void pc_walk_launch(float x,float y,float z);
void pc_walk_velocity(float* v);
void pc_walk_jacked();
void pc_walk_resume(float x, float y, float z);
int pc_walk_spawn(pc_world_view *view);
void pc_walk_move(pc_world_view *view, const pc_actions *input, float turn, float look, float dt);
#ifdef __cplusplus
}
#endif
