#include "platform/pc/script_stream.h"
#include "platform/pc/online_world.h"
#include "platform/pc/world_view.h"
#include "platform/pc/game_state_bridge.h"
#include "engine/world_memory.h"
#ifndef _WIN32
#include "platform/pc/assets/lowend.h"
#include "platform/pc/hud.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/mp_projection.h"
#include "platform/pc/entity_view.h"
#include "platform/pc/atmosphere.h"
#include "platform/pc/gameplay.h"
void pc_draw_signal(int id,const float* matrix);
int pc_prop_pose(const ipl_instance* in,float* pose);
#endif

#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PC_PI 3.14159265358979323846f

struct pc_placement {
    const ide_object *object;
    pc_model_slot *slot;
    float switch_distance;
    uint32_t cell_next, nearby_next;
    uint8_t covered, pending;
};

#ifndef __vita__
enum { GridSide = 64 };
struct pc_grid {
    struct pc_placement *items;
    uint32_t cells[GridSide * GridSide], first;
    int left, right, bottom, top;
    uint32_t bits[];
};

static int map_cell(float x) {
    return (int)fminf(GridSide-1, fmaxf(0, floorf(x/128.f)+GridSide/2));
}

// Cell links and nearby links are one-based. Restore IPL order so that
// cache misses, linked LODs and alpha-tested draws keep their priority.
static uint32_t nearby_list(pc_world_view *view) {
    struct pc_grid *grid=view->grid;
    const float range=view->view_range+.01f;
    const int left=map_cell(view->x-range), right=map_cell(view->x+range);
    const int bottom=map_cell(view->y-range), top=map_cell(view->y+range);
    if (grid->left==left && grid->right==right && grid->bottom==bottom && grid->top==top)
        return grid->first;
    grid->left=left;
    grid->right=right;
    grid->bottom=bottom;
    grid->top=top;
    for (int y=bottom;y<=top;++y)
        for (int x=left;x<=right;++x)
            for (uint32_t n=grid->cells[y*GridSide+x];n;n=grid->items[n-1].cell_next)
                grid->bits[(n-1)/32]|=1u<<((n-1)%32);
    uint32_t *tail=&grid->first;
    for (size_t w=0;w<(view->world.instance_count+31)/32;++w) {
        uint32_t bits=grid->bits[w];
        grid->bits[w]=0;
        while (bits) {
            uint32_t i=(uint32_t)(w*32)+__builtin_ctz(bits);
            *tail=i+1;
            tail=&grid->items[i].nearby_next;
            bits&=bits-1;
        }
    }
    *tail=0;
    return grid->first;
}
#endif

int pc_world_open(pc_world_view *view, const char *source) {
    memset(view, 0, sizeof *view);
    if (!original_world_open(&view->world, source)) return 0;
#ifndef __vita__
    const size_t n=view->world.instance_count;
    if (n>SIZE_MAX/sizeof(struct pc_placement) || n>UINT32_MAX) {
        original_world_close(&view->world);
        return 0;
    }
    view->grid=world_records(1,sizeof *view->grid+((n+31)/32)*sizeof(uint32_t));
    if (!view->grid) { original_world_close(&view->world); return 0; }
    view->grid->left=-1;
    view->grid->items = world_records(view->world.instance_count, sizeof *view->grid->items);
    if (!view->grid->items) {
        world_release(view->grid);
        view->grid=NULL;
        original_world_close(&view->world);
        return 0;
    }
    for (size_t i = 0; i < view->world.instance_count; ++i) {
        const ipl_instance *item = view->world.instances + i;
        const ide_object *object = original_world_model(&view->world, item->model);
        view->grid->items[i].object = object;
        if (item->lod < 0 || !object) continue;
        struct pc_placement *parent = &view->grid->items[item->lod];
        parent->switch_distance = fmaxf(parent->switch_distance, fmaxf(110.f, object->draw_distance));
    }
    // A child can be far from its parent. Index by the same anchor used
    // by the exact range test, after resolving every parent model.
    for (size_t i=0;i<n;++i) {
        const ipl_instance *anchor=&view->world.instances[i];
        if (anchor->lod>=0 && view->grid->items[anchor->lod].object)
            anchor=&view->world.instances[anchor->lod];
        uint32_t *head=&view->grid->cells[map_cell(anchor->transform[0])+GridSide*map_cell(anchor->transform[1])];
        view->grid->items[i].cell_next=*head;
        *head=(uint32_t)i+1;
    }
#endif
    pc_water_open(&view->world.files);
#ifndef _WIN32
    pc_sky_open(&view->world.files);
#endif
    pc_world_set_low_end(view, 0);
    view->x = 2495.0f;
    view->y = -1664.0f;
    view->z = 15.2f;
    view->yaw = -0.35f;
    view->clock = (sa_clock){12, 0, 1, 1, 4, 0};
    fprintf(stderr, "Original game: %zu models, %zu map placements\n",
            view->world.model_count, view->world.instance_count);
    return 1;
}

#ifndef __vita__
static void clear_cache(pc_world_view *view) {
    for (unsigned i = 0; i < view->model_limit; ++i) {
        if (view->cache[i].loaded > 0) dff_free_model(&view->cache[i].mesh);
        world_release(view->cache[i].packed);
        view->cache[i] = (pc_model_slot){0};
    }
    for (unsigned i = 0; i < view->texture_limit; ++i) {
        if (view->textures[i].loaded > 0) glDeleteTextures(1, &view->textures[i].id);
        view->textures[i] = (pc_texture_slot){0};
    }
    memset(view->model_hint, 0, sizeof view->model_hint);
    memset(view->texture_head, 0, sizeof view->texture_head);
    view->texture_count = 0;
}

#endif

void pc_world_set_low_end(pc_world_view *view, int enabled) {
#ifndef __vita__
    unsigned models = enabled ? 256 : PC_MODEL_CACHE;
    unsigned textures = enabled ? 1024 : PC_TEXTURE_CACHE;
    if (enabled != view->low_end) {
        clear_cache(view);
#ifndef _WIN32
        // Keep the stream open for already initialized collision records.
        if (enabled && !view->packed) {
            const char *path=getenv("SANOPENDREAS_PC_PACK");
            view->packed=pc_pack_open(&view->world.files,path ? path : PC_PACK_PATH);
            fprintf(stderr,"Low-End assets: %s\n",view->packed ? "packed" : "original fallback");
        }
#endif
    }
    view->model_limit = models;
    view->texture_limit = textures;
#endif
    view->view_range = enabled ? 200.f : PC_VIEW_RANGE;
    view->read_limit = enabled ? 8 : 16;
    view->low_end = enabled;
}

void pc_world_close(pc_world_view *view) {
#ifndef __vita__
    clear_cache(view);
    if (view->grid) world_release(view->grid->items);
    world_release(view->grid);
    view->grid=NULL;
#endif
#ifndef _WIN32
    pc_sky_close();
    pc_pack_close();
#endif
    pc_water_close();
    original_world_close(&view->world);
}

#ifndef __vita__
// Vita always draws the converted map via view->draw_map.
#ifndef _WIN32
static int valid_mesh(const uint8_t *p, size_t bytes, float *radius) {
    float max2=0;
    const uint8_t *end=p+bytes;
    while (p<end) {
        if ((size_t)(end-p)<sizeof(pc_geometry)) return 0;
        const pc_geometry *g=(const pc_geometry *)p;
        p+=sizeof *g;
        if (!g->vertices || g->vertices>(size_t)(end-p)/sizeof(pc_vertex)) return 0;
        const pc_vertex *vertices=(const pc_vertex *)p;
        for (unsigned i=0;i<g->vertices;++i) {
            const float *v=vertices[i].xyz;
            float d=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
            if (d>max2) max2=d;
        }
        p+=g->vertices*sizeof(pc_vertex);
        for (unsigned m=0;m<g->batches;m++) {
            if ((size_t)(end-p)<sizeof(pc_batch)) return 0;
            const pc_batch *b=(const pc_batch *)p;
            p+=sizeof *b;
            if (b->texture[sizeof b->texture-1] || b->count%3 || b->count>(size_t)(end-p)/2) return 0;
            const uint16_t *indices=(const uint16_t *)p;
            for (unsigned i=0;i<b->count;i++) if (indices[i]>=g->vertices) return 0;
            size_t span=(b->count*2+3)&~3u;
            if (span>(size_t)(end-p)) return 0;
            p+=span;
        }
    }
    *radius=sqrtf(max2)+1.f;
    return p==end;
}
#endif

static pc_model_slot *mesh_for(pc_world_view *view, const ide_object *object) {
    uint16_t *hint = &view->model_hint[(unsigned)object->id % 2048];
    pc_model_slot *oldest = &view->cache[*hint];
    if (oldest->loaded && oldest->id == object->id) {
        oldest->last_used = view->frame;
        return oldest->loaded > 0 ? oldest : NULL;
    }
    for (unsigned i = 0; i < view->model_limit; i++) {
        pc_model_slot *slot = &view->cache[i];
        if (!slot->loaded) { oldest = slot; break; }
        if (slot->id == object->id) {
            *hint = (uint16_t)i;
            slot->last_used = view->frame;
            return slot->loaded > 0 ? slot : NULL;
        }
        if (slot->last_used < oldest->last_used) oldest = slot;
    }
    if (oldest->loaded && oldest->last_used == view->frame) return NULL;
    if (view->mesh_reads >= view->read_limit) return NULL;
    view->mesh_reads++;
    *hint = (uint16_t)(oldest - view->cache);
    if (oldest->loaded > 0) dff_free_model(&oldest->mesh);
    world_release(oldest->packed);
    oldest->packed=NULL;
    oldest->mesh = (dff_model){0};
    oldest->id = object->id;
    oldest->last_used = view->frame;
#ifndef _WIN32
    if (view->low_end && view->packed) {
        const pc_pack_entry *e=pc_find(pc_key(PC_MESH,object->txd,object->name));
        uint8_t *data=pc_unpack_alloc(e);
        if (data && valid_mesh(data,e->size,&oldest->radius)) {
            oldest->packed=data;
            oldest->packed_size=e->size;
            oldest->loaded=1;
            return oldest;
        }
        world_release(data);
    }
#endif
    oldest->loaded = original_world_load_mesh(&view->world, object, &oldest->mesh) ?
                     1 : -1;
    // The render cache owns this mesh. Convert to GL coordinates once
    // so each material can index the original vertex and UV arrays.
    double max2=0;
    for (unsigned g=0;g<oldest->mesh.geometry_count;++g) {
        dff_geometry *geo=&oldest->mesh.geometries[g];
        for (unsigned i=0;geo->vertices && i<geo->vertex_count;++i) {
            double *v=geo->vertices+3*i;
            double y=v[1];
            v[1]=v[2];
            v[2]=-y;
            double d=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
            if (d>max2) max2=d;
        }
    }
    oldest->radius=(float)sqrt(max2)+1.f;
    return oldest->loaded > 0 ? oldest : NULL;
}

static unsigned texture_bucket(const char *txd, const char *name) {
    uint32_t key = 2166136261u;
    for (const char *p = txd; *p; ++p) key = (key ^ (uint8_t)*p) * 16777619u;
    key *= 16777619u; // Separate dictionary and material names.
    for (const char *p = name; *p; ++p) key = (key ^ (uint8_t)*p) * 16777619u;
    return key % 4096;
}

static unsigned texture_for(pc_world_view *view, const char *txd, const char *name) {
    if (strlen(txd) >= sizeof view->textures[0].txd || strlen(name) >= sizeof view->textures[0].name) return 0;
    uint16_t *head = &view->texture_head[texture_bucket(txd, name)];
    for (unsigned i = *head; i;) {
        pc_texture_slot *slot = &view->textures[i - 1];
        if (!strcmp(slot->txd, txd) && !strcmp(slot->name, name)) {
            slot->last_used = view->frame;
            return slot->id;
        }
        i = slot->next;
    }
    pc_texture_slot *oldest;
    if (view->texture_count < view->texture_limit) {
        oldest = &view->textures[view->texture_count++];
    } else {
        if (!view->texture_limit) return 0;
        oldest = view->textures;
        for (unsigned i = 1; i < view->texture_limit; ++i)
            if (view->textures[i].last_used < oldest->last_used) oldest = &view->textures[i];
        if (oldest->last_used == view->frame) return 0;
        uint16_t *link = &view->texture_head[texture_bucket(oldest->txd, oldest->name)];
        while (*link && &view->textures[*link - 1] != oldest)
            link = &view->textures[*link - 1].next;
        *link = oldest->next;
        if (oldest->loaded > 0) glDeleteTextures(1, &oldest->id);
    }
    oldest->next = *head;
    *head = (uint16_t)(oldest - view->textures + 1);
    uint8_t *rgba = NULL;
    uint16_t width = 0, height = 0;
#ifndef _WIN32
    if (view->low_end && view->packed) {
        const pc_pack_entry *e=pc_find(pc_key(PC_TEXTURE,txd,name));
        if (e) {
            width=e->extra&65535;
            height=e->extra>>16;
            if (width<=256 && height<=256 && e->size==4u*width*height) rgba=pc_unpack_alloc(e);
        }
    }
#endif
    int from_pack = rgba != NULL;
    int loaded = from_pack || original_world_load_texture(&view->world, txd, name,
                                              &rgba, &width, &height);
    oldest->loaded = loaded ? 1 : -1;
    oldest->id = 0;
    if (loaded) {
        glGenTextures(1, &oldest->id);
        glBindTexture(GL_TEXTURE_2D, oldest->id);
#ifdef GL_GENERATE_MIPMAP
        // Linux requests a compatibility context with OpenGL 2.1.
        glTexParameteri(GL_TEXTURE_2D, GL_GENERATE_MIPMAP, GL_TRUE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
#else
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
#endif
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, width, height, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, rgba);
        if (from_pack) world_release(rgba);
        else free(rgba);
    }
    snprintf(oldest->txd, sizeof oldest->txd, "%s", txd);
    snprintf(oldest->name, sizeof oldest->name, "%s", name);
    oldest->last_used = view->frame;
    return oldest->id;
}

static void instance_matrix(const ipl_instance *instance, GLfloat m[16]) {
    double r[9];
    ipl_rotation(instance->transform[3], instance->transform[4],
                 instance->transform[5], instance->transform[6], r);
    const GLfloat matrix[16] = {
        (GLfloat)r[0], (GLfloat)r[2], (GLfloat)-r[1], 0,
        (GLfloat)r[6], (GLfloat)r[8], (GLfloat)-r[7], 0,
        (GLfloat)-r[3], (GLfloat)-r[5], (GLfloat)r[4], 0,
        0, 0, 0, 1
    };
    memcpy(m, matrix, sizeof matrix);
}

#ifndef _WIN32
static unsigned stock_material(pc_world_view* view,const mp_material* mat) {
    if (!mat || mat->kind!=1 || mat->model>=32768 || !*mat->texture) return 0;
    unsigned id=*mat->txd ? texture_for(view,mat->txd,mat->texture) : 0;
    if (!id) {
        const ide_object* source=original_world_model(&view->world,mat->model);
        if (source && *source->txd && strcmp(source->txd,mat->txd))
            id=texture_for(view,source->txd,mat->texture);
    }
    return id;
}
#if !defined(__vita__) && !defined(__3DS__)
int mp_bind_stock_material(void* view,const mp_material* mat) {
    unsigned id=stock_material(view,mat);
    if (id) glBindTexture(GL_TEXTURE_2D,id);
    return id!=0;
}
#endif
static unsigned replacement(pc_world_view* view,const mp_material* mat,unsigned fallback) {
    if (!mat) return fallback;
    unsigned id=mp_material_texture(mat);
    if (!id) id=stock_material(view,mat);
    return id ? id : fallback;
}
static void draw_packed(pc_world_view *view, const pc_model_slot *slot,
                        const ide_object *object, const uint8_t light[3],const mp_placement* online,int layer) {
    const uint8_t *p=slot->packed, *end=p+slot->packed_size;
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    while (p<end) {
        const pc_geometry *g=(const pc_geometry *)p;
        const pc_vertex *v=(const pc_vertex *)(g+1);
        glVertexPointer(3,GL_FLOAT,sizeof *v,v->xyz);
        glTexCoordPointer(2,GL_FLOAT,sizeof *v,v->uv);
        p=(const uint8_t *)(v+g->vertices);
        for (unsigned m=0;m<g->batches;m++) {
            const pc_batch *b=(const pc_batch *)p;
            p+=sizeof *b;
            if (layer>=0 && b->material!=layer) {
                p+=(b->count*2+3)&~3u;
                continue;
            }
            unsigned texture=*b->texture ? texture_for(view,object->txd,b->texture) : 0;
            const mp_material* mat=online && b->material<16 ? online->materials[b->material] : NULL;
            texture=replacement(view,mat,texture);
            uint8_t rgba[4];
            const uint8_t* c=mp_tint(mat,b->color,rgba);
            if (texture) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D,texture);
            } else glDisable(GL_TEXTURE_2D);
            glColor4ub(c[0]*light[0]/255,c[1]*light[1]/255,c[2]*light[2]/255,mat && mat->color ? c[3] : 255);
            glDrawElements(GL_TRIANGLES,b->count,GL_UNSIGNED_SHORT,p);
            p+=(b->count*2+3)&~3u;
        }
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}
#endif

static void draw_model(pc_world_view *view, const dff_model *model,
                       const ide_object *object, const uint8_t light[3],const mp_placement* online,int layer) {
    uint16_t indices[1536];
    glEnableClientState(GL_VERTEX_ARRAY);
    for (uint32_t g = 0; g < model->geometry_count; g++) {
        const dff_geometry *geometry = &model->geometries[g];
        if (!geometry->vertices || !geometry->triangles) continue;
        glVertexPointer(3,GL_DOUBLE,0,geometry->vertices);
        if (geometry->uvs) {
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2,GL_DOUBLE,0,geometry->uvs);
        } else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        uint32_t groups = geometry->material_count ? geometry->material_count : 1;
        for (uint32_t m = 0; m < groups; m++) {
            if (layer>=0 && m!=(unsigned)layer) continue;
            unsigned texture = 0;
            if (m < geometry->material_count) {
                const dff_material *material = &geometry->materials[m];
                if (*material->texture && geometry->uvs)
                    texture = texture_for(view, object->txd, material->texture);
                const mp_material* mat=online && m<16 ? online->materials[m] : NULL;
#ifndef _WIN32
                texture=replacement(view,mat,texture);
#endif
                uint8_t rgba[4];
                const uint8_t* c=mp_tint(mat,material->rgba,rgba);
                glColor4ub(c[0]*light[0]/255,c[1]*light[1]/255,c[2]*light[2]/255,mat && mat->color ? c[3] : 255);
            } else {
                unsigned tint = (unsigned)object->id * 2654435761u;
                glColor3ub((GLubyte)(130 + (tint & 31)),
                           (GLubyte)(135 + ((tint >> 8) & 31)), 145);
            }
            if (texture) {
                glEnable(GL_TEXTURE_2D);
                glBindTexture(GL_TEXTURE_2D, texture);
            } else glDisable(GL_TEXTURE_2D);
            unsigned count=0;
            for (uint32_t t = 0; t < geometry->triangle_count; t++) {
                const uint16_t *triangle = geometry->triangles + t * 4;
                if (triangle[3] != m ||
                    triangle[0] >= geometry->vertex_count ||
                    triangle[1] >= geometry->vertex_count ||
                    triangle[2] >= geometry->vertex_count) continue;
                memcpy(indices+count,triangle,3*sizeof(*indices));
                count+=3;
                if (count==sizeof indices/sizeof *indices) {
                    glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_SHORT,indices);
                    count=0;
                }
            }
            if (count) glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_SHORT,indices);
        }
    }
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
}

static void draw_map(pc_world_view *view, const unsigned char light[3]) {
#ifndef _WIN32
    extern int pc_current_area(void);
    const int area=pc_current_area();
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, .45f);
    int count,first;
    mp_render_item* plan=mp_render_plan(view->x,view->z,-view->y,view->view_range,&count,&first);
    // Leave a quarter of the read budget for streets and buildings.
    unsigned limit=view->read_limit;
    view->read_limit-=limit/4;
    for (int i=first;i>=0;i=plan[i].next) {
        const mp_placement* p=plan[i].place;
        if (p->custom) continue;
        const ide_object* obj=original_world_model(&view->world,p->model);
        pc_model_slot* slot=obj ? mesh_for(view,obj) : NULL;
        if (slot) plan[i].cache=(int)(slot-view->cache);
    }
    for (int i=0;i<count;i++) {
        const mp_placement* p=plan[i].place;
        if (!p->custom && plan[i].cache<0) continue;
        if (p->custom && mp_draw_custom(p,light,view)) continue;
        const float* m=p->matrix;
        const int fallback=mp_custom_fallback(p);
        const ide_object* obj=original_world_model(&view->world,fallback);
        if (!obj && fallback!=p->model) obj=original_world_model(&view->world,p->model);
        pc_model_slot* slot=plan[i].cache>=0 ? &view->cache[plan[i].cache] : (obj ? mesh_for(view,obj) : NULL);
        if (!slot) continue;
        glPushMatrix();
        glMultMatrixf(m);
        if (slot->packed) draw_packed(view,slot,obj,light,p,-1);
        else draw_model(view,&slot->mesh,obj,light,p,-1);
        glPopMatrix();
    }
    view->read_limit=limit;
#endif
#ifdef _WIN32
    const int area=0;
#endif
    struct pc_placement *items=view->grid->items;
    const uint32_t start=nearby_list(view);
    // Resolve detailed meshes before their parent. Cache entries touched
    // this frame cannot be evicted until the following frame.
    for (uint32_t n=start;n;n=items[n-1].nearby_next) {
        const size_t i=n-1;
        // A missing or nested parent can be outside the current cell window.
        const int parent=view->world.instances[i].lod;
        if (parent>=0) items[parent].slot=NULL;
        items[i].slot = NULL;
        items[i].covered = items[i].pending = 0;
    }
    for (int pass = 0; pass < 3; ++pass) {
        for (uint32_t n=start;n;n=items[n-1].nearby_next) {
            const size_t i=n-1;
            const ipl_instance *instance = &view->world.instances[i];
            struct pc_placement *item = items + i;
            const ide_object *object = item->object;
            if (!object || (instance->area!=area && instance->area!=13) || (item->covered && !item->pending)) continue;
            if ((item->switch_distance > 0) != (pass == 2)) continue;
            const int hour = (int)view->clock.hour;
            if (object->on != object->off &&
                (object->on < object->off ? hour < object->on || hour >= object->off :
                                            hour < object->on && hour >= object->off)) continue;
            // Every member of a linked group switches at the same distance.
            struct pc_placement *parent = instance->lod < 0 ? NULL : &items[instance->lod];
            const ipl_instance *anchor = parent && parent->object ? &view->world.instances[instance->lod] : instance;
            const float dx = (float)anchor->transform[0] - view->x;
            const float dy = (float)anchor->transform[1] - view->y;
            const float d2 = dx * dx + dy * dy;
            if (d2 > view->view_range * view->view_range || (pass < 2 && (d2 >= 110.f * 110.f) != pass)) continue;
            if (parent && parent->object && d2 > parent->switch_distance * parent->switch_distance) continue;
#ifndef _WIN32
            const double* pos=instance->transform;
            if (mp_removed(instance->model,pos[0],pos[1],pos[2])) {
                if (parent) parent->covered=1;
                continue;
            }
#endif
            item->slot = mesh_for(view, object);
            if (parent) {
                if (item->slot) parent->covered = 1;
                else parent->pending = 1;
            }
        }
    }
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, .45f);
    for (uint32_t n=start;n;n=items[n-1].nearby_next) {
        const size_t i=n-1;
        const struct pc_placement *item = items + i;
        if (!item->slot) continue;
        const ipl_instance *instance = &view->world.instances[i];
        if (instance->lod >= 0 && items[instance->lod].slot) continue;
        int layer=-1;
#ifndef _WIN32
        if (pc_tag_model(instance->model))
            layer=pc_tag_layer(instance->transform[0],instance->transform[1],instance->transform[2]);
#endif
#ifndef _WIN32
        float pose[7];
        int fallen=pc_prop_pose(instance,pose);
        // Moved props and signal glows can extend past the original mesh.
        if (!fallen && (instance->model<1283 || instance->model>1352) &&
            !pc_map_visible(instance->transform[0],instance->transform[1],
                            instance->transform[2],item->slot->radius)) continue;
#endif
        GLfloat m[16];
        instance_matrix(instance, m);
        glPushMatrix();
        glTranslatef((GLfloat)instance->transform[0],
                     (GLfloat)instance->transform[2],
                     (GLfloat)-instance->transform[1]);
#ifndef _WIN32
        if (fallen) {
            glTranslatef(pose[0],pose[2]-pose[6],-pose[1]);
            glRotatef(pose[3],pose[4],0,pose[5]);
            glTranslatef(0,pose[6],0);
        }
#endif
        glMultMatrixf(m);
#ifndef _WIN32
        if (item->slot->packed) draw_packed(view,item->slot,item->object,light,NULL,layer);
        else
#endif
        draw_model(view, &item->slot->mesh, item->object, light,NULL,layer);
#ifndef _WIN32
        if (!fallen && instance->model>=1283 && instance->model<=1352)
            pc_draw_signal(instance->model,m);
#endif
        glPopMatrix();
    }
    glDisable(GL_ALPHA_TEST);
}

#endif // !__vita__

void pc_world_draw(pc_world_view *view, int width, int height) {
    if (width < 1 || height < 1) return;
    glViewport(0, 0, width, height);
    int connecting=0;
#ifndef _WIN32
    if (view->draw_vehicle && !pc_process_world()) {
        glClearColor(0,0,0,1);
        glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
        return;
    }
    mp_camera saved;
    connecting=mp_connect_view(view,&saved);
    mp_lens lens={view->yaw,view->pitch,0,0};
    const int fixed=!connecting && mp_render_view(view,&saved,&lens);
#endif
    pc_environment env;
    pc_environment_update(&view->clock, view->clock_fraction, view->x, view->y, view->z,
                          view->view_range, &env);
    const GLfloat fog[4] = {env.horizon[0]/255.f, env.horizon[1]/255.f, env.horizon[2]/255.f, 1};
    glClearColor(fog[0], fog[1], fog[2], 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    float halfHeight=.7f,roll=0,yaw=view->yaw,pitch=view->pitch;
#ifndef _WIN32
    halfHeight=fixed ? lens.halfHeight : pc_game_half_height(pc_weapon_zoom());
    roll=lens.roll; yaw=lens.yaw; pitch=lens.pitch;
#endif
    const float screenAspect=(float)width/height;
    const float extent=roll ? hypotf(1,screenAspect) : 1;
    if (roll) {
        glScalef(1/screenAspect,1,1);
        glRotatef(roll,0,0,1);
    }
    const float horizon=fmaxf(-extent-1,tanf(pitch)/halfHeight);
    glBegin(GL_QUADS);
    glColor3ubv(env.horizon);
    glVertex2f(-extent,horizon); glVertex2f(extent,horizon);
    glColor3ubv(env.top);
    glVertex2f(extent,horizon+1); glVertex2f(-extent,horizon+1);
    glVertex2f(-extent,horizon+1); glVertex2f(extent,horizon+1);
    glVertex2f(extent,horizon+1+2*extent); glVertex2f(-extent,horizon+1+2*extent);
    glEnd();
#ifndef _WIN32
    pc_sky_draw(yaw,pitch,halfHeight,screenAspect,view->low_end,roll);
#endif
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogf(GL_FOG_START, env.fog_start);
    glFogf(GL_FOG_END, env.fog_end);
    glFogfv(GL_FOG_COLOR, fog);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    const double aspect = (double)width / height;
    view->aspect = (float)aspect;
    const double top=.1*halfHeight;
    glFrustum(-top * aspect, top * aspect, -top, top, 0.1, view->view_range + 50.0);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    if (roll) glRotatef(roll,0,0,1);
    glRotatef(pitch * (180.0f / PC_PI), 1, 0, 0);
    glRotatef(yaw * (180.0f / PC_PI), 0, 1, 0);
    glTranslatef(-view->x, -view->z, view->y);
    view->frame++;
    view->mesh_reads = 0;
#ifndef _WIN32
    pc_entity_view(view->x,view->y,view->z,yaw,pitch,halfHeight,view->aspect,
                       view->view_range+50.f,view->low_end,roll);
#endif
    if (view->draw_map) view->draw_map(env.light);
#ifndef __vita__
    else {
        unsigned limit=view->read_limit;
#ifndef _WIN32
        float sx,sy;
        if (pc_scene_scan(&sx,&sy)) {
            for (int y=map_cell(sy-80);y<=map_cell(sy+80);y++)
                for (int x=map_cell(sx-80);x<=map_cell(sx+80);x++)
                    for (uint32_t n=view->grid->cells[y*GridSide+x];n;n=view->grid->items[n-1].cell_next) {
                        const ipl_instance* p=&view->world.instances[n-1];
                        if (view->grid->items[n-1].object)
                            pc_scene_offer(p->model,p->area,p->transform[0],p->transform[1],p->transform[2]);
                    }
        }
        int ids[PC_SCRIPT_MODELS+PC_SCENE_MODELS];
        unsigned count=pc_script_models(ids);
        count+=pc_scene_models(ids+count);
        for (unsigned i=0;i<count;++i) {
            int id=ids[i];
            if (id<300 || (id>=400 && id<=611)) continue;
            const ide_object* object=original_world_model(&view->world,id);
            if (object) mesh_for(view,object);
        }
        if (!pc_ambient_streaming()) view->read_limit=0;
#endif
        draw_map(view,env.light);
        view->read_limit=limit;
    }
#endif
    if (!connecting) {
        if (view->draw_vehicle) view->draw_vehicle(env.light);
        if (view->draw_peds) view->draw_peds(env.light);
        if (view->draw_actor) view->draw_actor(env.light);
    }
    pc_water_draw(view);
#ifndef _WIN32
    if (connecting) mp_draw_class(env.light);
    else if (view->draw_vehicle) pc_draw_world_blips(view);
    if (connecting || fixed) mp_restore_view(view,&saved);
#endif
    glDisable(GL_FOG);
    glDisable(GL_DEPTH_TEST);
#ifndef _WIN32
    pc_weather_overlay(yaw,(float)width/height,view->low_end);
#endif
}
