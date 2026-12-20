#pragma once
#include "platform/pc/assets/lowend.h"
#include <string.h>

// Little endian, no pointers. Index zero denotes a missing model or texture.
#define VW_MAGIC 0x34445756u
enum { VW_LIMIT = 65536, VW_PLACES = 65536, VW_MAX = 2 * 1024 * 1024, VW_SIDE = 128 };
// Directory trailer. Model IDs are independent of map placements.
// Texture lookup uses the same case-insensitive key as the PC cache.
enum { VW_MODELS=20000 };
// Optional catalog extension in previously unused slots. Mesh keys become
// TXD prefixes after conversion. Older packs have a zero key at index 0.
#define VW_TXD_PREFIXES 0x54584401u
typedef struct {
    uint16_t mesh[VW_MODELS];
    uint64_t key[VW_LIMIT];
} vw_catalog;
typedef struct {
    uint32_t magic, records, places, directory, checksum;
} vw_header;
typedef struct {
    uint32_t offset, compressed, size;
    uint16_t width, height;
} vw_record;
typedef struct {
    float matrix[16], range;
    uint32_t mesh, parent, instance;
    int32_t model, on, off;
    uint32_t area;
} vw_place;

// Same geometry as the PC cache, with a record index replacing the texture name.
static inline uint32_t vw_texture(const pc_batch *b) {
    uint32_t id;
    memcpy(&id, b->texture, sizeof id);
    return id;
}
