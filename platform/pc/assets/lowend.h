#pragma once
#include "tools/portable/gamefiles.h"
#ifdef __cplusplus
extern "C" {
#endif

// PC-only little-endian format. No native pointers, long or size_t on disk.
enum { PC_MESH=1, PC_TEXTURE, PC_COLLISION, PC_ANIM, PC_PACK_VERSION=3 };
typedef struct { uint32_t magic, version, source, count, directory, checksum; } pc_pack_header;
typedef struct {
    uint64_t key;
    uint32_t offset, compressed, size, extra;
} pc_pack_entry;
typedef struct { float xyz[3], uv[2]; } pc_vertex;
typedef struct { uint32_t count; uint8_t color[4]; char texture[126]; uint16_t material; } pc_batch;
typedef struct { uint32_t vertices, batches; } pc_geometry;
#define PC_PACK_MAGIC 0x4b504153u
#define PC_PACK_MAX (32u*1024*1024)
#define PC_PACK_PATH "build/pc-lowend.pak"

static inline uint64_t pc_key_part(uint64_t hash,const char *part) {
    const unsigned char *p=(const unsigned char *)part;
    do {
        unsigned c=*p;
        if (c>='A' && c<='Z') c+=32;
        hash=(hash^c)*1099511628211ULL;
    } while (*p++);
    return hash;
}
static inline uint64_t pc_group_key(unsigned kind,const char *group) {
    return pc_key_part(14695981039346656037ULL ^ kind,group);
}
uint64_t pc_key(unsigned kind, const char *group, const char *name);
uint32_t pc_source_id(gamefiles *files);
int pc_pack_open(gamefiles *files, const char *path);
void pc_pack_close(void);
const pc_pack_entry *pc_find(uint64_t key);
int pc_unpack(const pc_pack_entry *entry, void *dst);
void *pc_unpack_alloc(const pc_pack_entry *entry);
#ifdef __cplusplus
}
#endif
