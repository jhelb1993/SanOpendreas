#define _POSIX_C_SOURCE 200809L
#include "engine/original_world.h"
#include "engine/world_memory.h"
#include "platform/vita/world_pack.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include <zlib.h>

void *world_records(size_t n, size_t bytes) { return calloc(n, bytes); }
void world_release(void *p) { free(p); }
static original_world world;
static FILE *out;
static char tmp[] = "build/vita/world.XXXXXX";
static vw_record records[VW_LIMIT];
static vw_catalog catalog;
static unsigned table[VW_LIMIT * 2], count, textures;
static void cleanup(void) { unlink(tmp); }
static void fail(const char *s) {
    fprintf(stderr, "Vita world conversion failed: %s\n", s);
    exit(1);
}
static unsigned lookup(uint64_t key) {
    unsigned i = key % (VW_LIMIT * 2);
    while (table[i] && catalog.key[table[i]] != key)
        i = (i + 1) % (VW_LIMIT * 2);
    return i;
}
static unsigned store(uint64_t key, void *data, unsigned bytes, unsigned w, unsigned h) {
    long pos = ftell(out);
    if (pos < 0 || pos > INT32_MAX - VW_MAX || count + 1 >= VW_LIMIT || bytes > VW_MAX)
        fail("pack limit");
    uLongf len = compressBound(bytes);
    void *buf = malloc(len);
    if (!buf || compress2(buf, &len, data, bytes, 1) != Z_OK || fwrite(buf, 1, len, out) != len)
        fail("write");
    free(buf);
    unsigned slot = lookup(key);
    catalog.key[++count] = key;
    table[slot] = count;
    records[count] = (vw_record){pos, len, bytes, w, h};
    return count;
}
static unsigned texture(const char *txd, const char *name) {
    if (!*name)
        return 0;
    uint64_t key = pc_key(PC_TEXTURE, txd, name);
    unsigned id = table[lookup(key)];
    if (id)
        return id;
    const pc_pack_entry *e = pc_find(key);
    if (!e)
        return 0;
    unsigned w = e->extra & 65535, h = e->extra >> 16;
    if (!w || !h || w > 256 || h > 256 || e->size != 4 * w * h)
        fail("texture size");
    uint8_t *src = pc_unpack_alloc(e);
    if (!src)
        fail("texture read");
    unsigned sx = w > VW_SIDE ? 2 : 1, sy = h > VW_SIDE ? 2 : 1, n = sx * sy;
    unsigned nw = w / sx, nh = h / sy;
    uint16_t dst[VW_SIDE * VW_SIDE];
    for (unsigned y = 0; y < nh; y++)
        for (unsigned x = 0; x < nw; x++) {
            unsigned c[4] = {0};
            for (unsigned j = 0; j < sy; j++)
                for (unsigned i = 0; i < sx; i++) {
                    const uint8_t *p = src + 4 * ((y * sy + j) * w + x * sx + i);
                    for (unsigned k = 0; k < 4; k++)
                        c[k] += p[k];
                }
            unsigned pixel = 0;
            for (unsigned k = 0; k < 4; k++)
                pixel = (pixel << 4) | ((c[k] + 8 * n) / (17 * n));
            dst[y * nw + x] = pixel;
        }
    free(src);
    textures++;
    return store(key, dst, nw * nh * 2, nw, nh);
}
static unsigned mesh(const ide_object *obj) {
    uint64_t key = pc_key(PC_MESH, obj->txd, obj->name);
    unsigned id = table[lookup(key)];
    if (id)
        return id;
    const pc_pack_entry *e = pc_find(key);
    if (!e)
        return 0;
    uint8_t *data = pc_unpack_alloc(e);
    if (!data || e->size > VW_MAX)
        fail("model read");
    unsigned off = 0;
    while (off < e->size) {
        if (e->size - off < sizeof(pc_geometry))
            fail("geometry");
        const pc_geometry *g = (const pc_geometry *)(data + off);
        off += sizeof *g;
        if (g->vertices > (e->size - off) / sizeof(pc_vertex))
            fail("vertices");
        off += g->vertices * sizeof(pc_vertex);
        for (unsigned i = 0; i < g->batches; i++) {
            if (e->size - off < sizeof(pc_batch))
                fail("batch");
            pc_batch *b = (pc_batch *)(data + off);
            off += sizeof *b;
            if (!memchr(b->texture, 0, sizeof b->texture) || b->count > (e->size - off) / 2)
                fail("material");
            uint32_t t = texture(obj->txd, b->texture);
            memset(b->texture, 0, sizeof b->texture);
            memcpy(b->texture, &t, sizeof t);
            off += (b->count * 2 + 3) & ~3u;
        }
    }
    if (off != e->size)
        fail("alignment");
    id = store(key, data, e->size, 0, 0);
    free(data);
    return id;
}
int main(int argc, char **argv) {
    if (argc != 2 || !original_world_open(&world, argv[1]) || !pc_pack_open(&world.files, PC_PACK_PATH))
        fail("open game or PC cache");
    int fd = mkstemp(tmp);
    if (fd < 0)
        fail("temporary file");
    atexit(cleanup);
    out = fdopen(fd, "wb");
    vw_header h = {.magic = VW_MAGIC};
    if (!out || fwrite(&h, sizeof h, 1, out) != 1)
        fail("header");
    vw_place *places = calloc(world.instance_count + 1, sizeof *places);
    unsigned *index = calloc(world.instance_count, sizeof *index);
    if (!places || !index)
        fail("allocation");
    for (size_t i = 0; i < world.instance_count; i++) {
        if (i % 5000 == 0)
            fprintf(stderr, "[convert] Vita/3DS placements %zu/%zu\n", i, (size_t)world.instance_count);
        const ipl_instance *in = &world.instances[i];
        const ide_object *o = original_world_model(&world, in->model);
        if (!o)
            continue;
        unsigned model = mesh(o);
        if (!model)
            continue;
        index[i] = ++h.places;
        const double *t = in->transform;
        double r[9];
        ipl_rotation(t[3], t[4], t[5], t[6], r);
        places[h.places] = (vw_place){
            {r[0], r[2], -r[1], 0, r[6], r[8], -r[7], 0, -r[3], -r[5], r[4], 0, t[0], t[2], -t[1], 1},
            0,
            model, 0, i, in->model, o->on, o->off, in->area};
    }
    for (size_t i = 0; i < world.instance_count; i++) {
        const ipl_instance *in = &world.instances[i];
        if (!index[i] || (size_t)in->lod >= world.instance_count || !index[in->lod])
            continue;
        unsigned parent = index[in->lod];
        places[index[i]].parent = parent;
        float dist = original_world_model(&world, in->model)->draw_distance;
        places[parent].range = fmaxf(places[parent].range, fmaxf(110, dist));
    }
    unsigned exterior=count-textures,missing=0;
    for (size_t i=0;i<world.model_count;i++) {
        const ide_object* obj=&world.models[i];
        if ((unsigned)obj->id>=VW_MODELS) continue;
        unsigned id=mesh(obj);
        if (id) catalog.mesh[obj->id]=id;
        else ++missing;
    }
    // The deduplication table no longer needs the original mesh keys.
    catalog.key[0]=VW_TXD_PREFIXES;
    for (size_t i=0;i<world.model_count;i++) {
        const ide_object* obj=&world.models[i];
        if ((unsigned)obj->id>=VW_MODELS) continue;
        unsigned id=catalog.mesh[obj->id];
        if (id) catalog.key[id]=pc_group_key(PC_TEXTURE,obj->txd);
    }
    printf("Online catalog: %u extra meshes, %u unavailable IDE entries\n",count-textures-exterior,missing);
    if (!textures || !h.places || h.places > VW_PLACES)
        fail("placement count");
    h.directory = ftell(out);
    h.records = count;
    unsigned a = count * sizeof(vw_record), b = h.places * sizeof(vw_place);
    h.checksum = crc32(crc32(0, (Bytef *)(records + 1), a), (Bytef *)(places + 1), b);
    h.checksum=crc32(h.checksum,(Bytef*)&catalog,sizeof catalog);
    if (fwrite(records + 1, 1, a, out) != a || fwrite(places + 1, 1, b, out) != b ||
        fwrite(&catalog,sizeof catalog,1,out)!=1 || fseek(out, 0, SEEK_SET) || fwrite(&h, sizeof h, 1, out) != 1 || fclose(out) ||
        rename(tmp, "build/vita/world.vw"))
        fail("publish");
    printf("Vita world: %u placements, %u models, %u textures, %u bytes\n", h.places, count - textures,
           textures, h.directory + a + b + (unsigned)sizeof catalog);
    free(places);
    free(index);
    pc_pack_close();
    original_world_close(&world);
}
