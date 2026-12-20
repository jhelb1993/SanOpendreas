#ifndef SANOPENDREAS_PC_WORLD_VIEW_H
#define SANOPENDREAS_PC_WORLD_VIEW_H

#include "engine/original_world.h"
#include "engine/clock.h"

#define PC_MODEL_CACHE 512
#define PC_TEXTURE_CACHE 2048
#define PC_VIEW_RANGE 350.0f

typedef struct {
    int32_t id;
    dff_model mesh;
    void *packed;
    unsigned packed_size;
    float radius;
    unsigned last_used;
    int loaded;
} pc_model_slot;

typedef struct {
    char txd[128], name[128];
    unsigned id, last_used;
    int8_t loaded;
    uint16_t next;
} pc_texture_slot;

typedef struct {
    original_world world;
#if !defined(__vita__) && !defined(__3DS__)
    struct pc_grid *grid;
#endif
    void (*draw_map)(const unsigned char light[3]);
    void (*draw_vehicle)(const unsigned char light[3]);
    void (*draw_peds)(const unsigned char light[3]);
    void (*draw_actor)(const unsigned char light[3]);
#if !defined(__vita__) && !defined(__3DS__)
    // The handheld renderers own their packed world caches in world.cpp.
    pc_model_slot cache[PC_MODEL_CACHE];
    pc_texture_slot textures[PC_TEXTURE_CACHE];
    // Model hints are zero-based. Texture chains use index + 1, zero ends a chain.
    uint16_t model_hint[2048], texture_head[4096];
    unsigned texture_count;
#endif
    unsigned frame, mesh_reads;
    unsigned model_limit, texture_limit, read_limit;
    float view_range;
    int low_end, packed, clock_paused;
    sa_clock clock;
    float clock_fraction;
    float x, y, z;
    float yaw, pitch, aspect;
} pc_world_view;

void pc_water_open(gamefiles *files);
void pc_water_draw(const pc_world_view *view);
void pc_water_close(void);
int pc_world_open(pc_world_view *view, const char *source);
void pc_world_set_low_end(pc_world_view *view, int enabled);
void pc_world_close(pc_world_view *view);
static inline void pc_world_move(pc_world_view *view, float world_x, float world_y, float turn,
                   float look, float vertical, float dt) {
    if (dt > 0.1f) dt = 0.1f;
    view->yaw += turn * dt;
    view->pitch += look * dt;
    if (view->pitch > 1.45f) view->pitch = 1.45f;
    if (view->pitch < -1.45f) view->pitch = -1.45f;
    view->x += world_x * dt;
    view->y += world_y * dt;
    view->z += vertical * dt;
    if (view->z < 1.0f) view->z = 1.0f;
    if (view->clock_paused) return;
    view->clock_fraction += dt;
    while (view->clock_fraction >= 1.0f) {
        view->clock_fraction -= 1.0f;
        sa_clock_next_minute(&view->clock);
    }
}
void pc_world_draw(pc_world_view *view, int width, int height);

#endif
