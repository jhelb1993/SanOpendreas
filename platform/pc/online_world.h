#pragma once
#include "src/multiplayer/material.h"
#ifdef __cplusplus
namespace world { struct SectorView; }
namespace pc_scm { int objectSectors(world::SectorView* out,int capacity); }
namespace mp_game {
int objectSector(world::SectorView* out,int capacity);
int collisionModel(int id);
void drawZones(float c,float s,float radius,float range);
}
extern "C" {
#endif
typedef struct {
    const mp_material* materials[16];
    int model,custom;
    float matrix[16],distance;
} mp_placement;
static inline const uint8_t* mp_tint(const mp_material* mat,const uint8_t* base,uint8_t* rgba) {
    if (!mat || (mat->kind!=2 && !mat->color)) return base;
    for (int i=0;i<4;i++) rgba[i]=mat->kind==2 ? 255 : (uint8_t)(mat->color>>(8*i));
    return rgba;
}
int mp_custom_fallback(const mp_placement*);
int mp_draw_custom(const mp_placement*,const unsigned char* light,void* view);
unsigned mp_material_texture(const mp_material*);
int mp_bind_stock_material(void* view,const mp_material*);
unsigned mp_text_texture(const mp_material* material);
unsigned mp_map_texture(const mp_material* material,unsigned fallback);
const mp_placement* mp_placements(int* count);
typedef struct {
    const mp_placement* place;
    int next,cache;
} mp_render_item;
mp_render_item* mp_render_plan(float x,float y,float z,float range,int* count,int* first);
int mp_removed(int id,float x,float y,float z);
#ifdef __cplusplus
}
#endif
