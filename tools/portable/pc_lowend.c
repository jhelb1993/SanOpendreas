#define _POSIX_C_SOURCE 200809L
#include "engine/original_world.h"
#include "engine/world_memory.h"
#include "platform/pc/assets/lowend.h"
#include "ifp.h"
#include "worldcol.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include <zlib.h>

void *world_records(size_t n,size_t size) { return calloc(n,size); }
void world_release(void *p) { free(p); }

static original_world world;
static FILE *output;
static pc_pack_entry directory[131072];
static unsigned slots[262144], count, totals[5], scaled;
static char temporary[]="build/pc-lowend.XXXXXX";
static void cleanup(void) { unlink(temporary); }
static void fail(const char *msg) { fprintf(stderr,"PC conversion failed: %s\n",msg); exit(1); }

static unsigned slot(uint64_t key) {
    unsigned i=key%262144;
    while (slots[i] && directory[slots[i]-1].key!=key) i=(i+1)%262144;
    return i;
}

static void store(unsigned kind,uint64_t key,const void *data,size_t size,uint32_t extra) {
    unsigned i=slot(key);
    if (slots[i]) return;
    long offset=ftell(output);
    if (count>=131072 || !size || size>PC_PACK_MAX || offset<0 || offset>INT32_MAX)
        fail("record limit");
    uLongf n=compressBound(size);
    Bytef *bytes=malloc(n);
    if (!bytes || compress2(bytes,&n,data,size,1)!=Z_OK || fwrite(bytes,1,n,output)!=n)
        fail("writing compressed record");
    free(bytes);
    directory[count]=(pc_pack_entry){key,offset,n,size,extra};
    slots[i]=++count;
    totals[kind]++;
}

static void texture(const char *txd,const char *name) {
    uint64_t key=pc_key(PC_TEXTURE,txd,name);
    if (slots[slot(key)]) return;
    uint8_t *pixels=NULL;
    uint16_t w,h;
    if (!original_world_load_texture(&world,txd,name,&pixels,&w,&h)) return;
    if (w>256 || h>256) ++scaled;
    while (w>256 || h>256) {
        unsigned nw=w>1 ? w/2 : 1, nh=h>1 ? h/2 : 1;
        for (unsigned y=0;y<nh;y++) for (unsigned x=0;x<nw;x++) {
            uint8_t *a=pixels+4*((size_t)y*2*w+2*x), *b=a+(h>1 ? w*4 : 0);
            unsigned dx=w>1 ? 4 : 0;
            for (unsigned c=0;c<4;c++)
                pixels[4*(y*nw+x)+c]=(a[c]+a[c+dx]+b[c]+b[c+dx]+2)/4;
        }
        w=nw; h=nh;
    }
    store(PC_TEXTURE,key,pixels,(size_t)w*h*4,w|((uint32_t)h<<16));
    free(pixels);
}

// Each geometry stores one shared vertex array followed by material batches
// with padded 16-bit index arrays. Positions already use OpenGL axes.
static void mesh(const ide_object *obj) {
    uint64_t key=pc_key(PC_MESH,obj->txd,obj->name);
    dff_model model={0};
    if (slots[slot(key)] || !original_world_load_mesh(&world,obj,&model)) return;
    uint64_t capacity=0;
    for (unsigned j=0;j<model.geometry_count;j++) {
        dff_geometry *g=model.geometries+j;
        capacity+=sizeof(pc_geometry)+(uint64_t)g->vertex_count*sizeof(pc_vertex)
            +((uint64_t)g->material_count+1)*(sizeof(pc_batch)+2)+6ull*g->triangle_count;
    }
    if (!capacity || capacity>PC_PACK_MAX) { dff_free_model(&model); return; }
    uint8_t *buf=calloc(1,capacity), *p=buf;
    if (!buf) fail("mesh allocation");
    for (unsigned j=0;j<model.geometry_count;j++) {
        dff_geometry *g=model.geometries+j;
        if (!g->vertices || !g->triangles || !g->vertex_count) continue;
        pc_geometry *head=(pc_geometry *)p;
        head->vertices=g->vertex_count;
        p+=sizeof *head;
        pc_vertex *vertices=(pc_vertex *)p;
        for (unsigned i=0;i<g->vertex_count;i++) {
            double *v=g->vertices+3*i;
            vertices[i]=(pc_vertex){{v[0],v[2],-v[1]},{0,0}};
            if (g->uvs) for (int k=0;k<2;k++) vertices[i].uv[k]=g->uvs[i*2+k];
        }
        p+=sizeof *vertices*g->vertex_count;
        for (unsigned m=0;m<(g->material_count ? g->material_count : 1);m++) {
            pc_batch *batch=(pc_batch *)p;
            uint16_t *indices=(uint16_t *)(batch+1);
            for (unsigned i=0;i<g->triangle_count;i++) {
                uint16_t *t=g->triangles+i*4;
                if (t[3]!=m || t[0]>=head->vertices || t[1]>=head->vertices || t[2]>=head->vertices) continue;
                memcpy(indices+batch->count,t,6);
                batch->count+=3;
            }
            if (!batch->count) continue;
            batch->material=m;
            if (g->material_count) {
                const dff_material *mat=g->materials+m;
                memcpy(batch->color,mat->rgba,4);
                if (g->uvs && *mat->texture) {
                    memcpy(batch->texture,mat->texture,sizeof batch->texture-1);
                    texture(obj->txd,batch->texture);
                }
            } else {
                unsigned tint=(unsigned)obj->id*2654435761u;
                batch->color[0]=130+(tint&31); batch->color[1]=135+((tint>>8)&31); batch->color[2]=145;
            }
            ++head->batches;
            p+=sizeof *batch+((batch->count*2+3)&~3u);
        }
    }
    if (p!=buf) store(PC_MESH,key,buf,p-buf,0);
    free(buf);
    dff_free_model(&model);
}

static void collisions(void) {
    for (unsigned pack=0;pack<2;pack++) for (size_t i=0;i<world.archive_count[pack];i++) {
        img_entry *e=world.archives[pack]+i;
        const char *ext=strrchr(e->name,'.');
        if (!ext || strcasecmp(ext,".col")) continue;
        uint8_t *bytes=malloc(e->size);
        if (!bytes || !gamefiles_read_range(&world.files,pack,e->offset,e->offset>>32,e->size,bytes))
            fail("reading collision archive");
        worldcol_entry *items=NULL;
        size_t n=0;
        if (worldcol_parse_archive(bytes,e->size,&items,&n)) {
            for (size_t k=0;k<n;k++) if (items[k].length>=24)
                store(PC_COLLISION,pc_key(PC_COLLISION,"",items[k].name),items[k].record,
                      items[k].length,items[k].radius);
            worldcol_free_archive(items,n);
        }
        free(bytes);
    }
    if (!totals[PC_COLLISION]) fail("no collision models");
}

static void animations(void) {
    uint8_t *raw=NULL,*data=NULL;
    size_t length,size;
    uint32_t in,out;
    ifp_options options={.keep_every=1};
    if (!gamefiles_read_file(&world.files,"anim/ped.ifp",&raw,&length) ||
        !ifp_convert(raw,length,&options,&data,&size,&in,&out) || in!=out)
        fail("ped.ifp");
    store(PC_ANIM,pc_key(PC_ANIM,"","anim/ped.ifp"),data,size,0);
    free(raw); free(data);
}

static int order(const void *a,const void *b) {
    uint64_t x=((const pc_pack_entry *)a)->key,y=((const pc_pack_entry *)b)->key;
    return (x>y)-(x<y);
}

int main(int argc,char **argv) {
    if (argc<2 || argc>3 || (argc==3 && strcmp(argv[2],"--force")))
        fail("usage: build/pc_lowend GAME_DIR [--force]");
    if (!original_world_open(&world,argv[1])) fail("opening game");
    if (argc==2 && pc_pack_open(&world.files,PC_PACK_PATH)) {
        pc_pack_close();
        original_world_close(&world);
        puts("PC Low-End pack is current");
        return 0;
    }
    pc_pack_header h={PC_PACK_MAGIC,PC_PACK_VERSION,pc_source_id(&world.files),0,0,0};
    if (!h.source) fail("fingerprinting source files");
    int fd=mkstemp(temporary);
    if (fd<0) fail("opening pack");
    atexit(cleanup);
    output=fdopen(fd,"wb");
    if (!output || fwrite(&h,sizeof h,1,output)!=1) fail("header");
    animations();
    collisions();
    for (size_t i=0;i<world.instance_count;i++) {
        if (i % 5000 == 0)
            fprintf(stderr, "[convert] Low-End placements %zu/%zu\n", i, (size_t)world.instance_count);
        const ipl_instance *in=world.instances+i;
        if (in->area) continue;
        const ide_object *obj=original_world_model(&world,in->model);
        if (obj) mesh(obj);
    }
    // Include script-only and interior models even without an exterior IPL.
    for (size_t i=0;i<world.model_count;i++) mesh(world.models+i);
    if (!totals[PC_MESH] || !totals[PC_TEXTURE]) fail("no drawable world");
    qsort(directory,count,sizeof *directory,order);
    h.count=count;
    h.directory=ftell(output);
    h.checksum=crc32(0,(Bytef *)directory,count*sizeof *directory);
    if (fwrite(directory,sizeof *directory,count,output)!=count || fseek(output,0,SEEK_SET)
        || fwrite(&h,sizeof h,1,output)!=1 || fclose(output) || rename(temporary,PC_PACK_PATH))
        fail("publishing pack");
    printf("%s: %u meshes, %u textures (%u resized), %u collisions, ped.ifp\n",
           PC_PACK_PATH,totals[1],totals[2],scaled,totals[3]);
    original_world_close(&world);
    return 0;
}
