#include "lowend.h"
#include "engine/world_memory.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

_Static_assert(sizeof(pc_pack_entry)==24 && sizeof(pc_batch)==136 && sizeof(pc_vertex)==20,
               "Unsupported PC pack layout");
static FILE *stream;
static pc_pack_entry *entries;
static uint32_t count;

uint64_t pc_key(unsigned kind, const char *group, const char *name) {
    uint64_t hash=14695981039346656037ULL ^ kind;
    const char *parts[]={group,name};
    for (int i=0;i<2;++i) {
        const unsigned char *p=(const unsigned char *)parts[i];
        do {
            unsigned c=*p;
            if (c>='A' && c<='Z') c+=32;
            hash=(hash^c)*1099511628211ULL;
        } while (*p++);
    }
    return hash;
}

// Sample the IMG directories and file contents without hashing gigabytes at boot.
uint32_t pc_source_id(gamefiles *files) {
    const char *paths[]={"models/gta3.img","models/gta_int.img","anim/ped.ifp","data/gta.dat"};
    uint32_t crc=0;
    for (unsigned i=0;i<4;++i) {
        char path[PATH_MAX];
        if (!gamefiles_resolve(files,paths[i],path)) return 0;
        FILE *f=fopen(path,"rb");
        if (!f) return 0;
        long n=fseek(f,0,SEEK_END) ? -1 : ftell(f);
        uint64_t size=n;
        crc=crc32(crc,(const Bytef *)&size,sizeof size);
        unsigned char buf[16384];
        int ok=n>0;
        for (long offset=0;ok && offset<n;) {
            size_t len=n-offset>(long)sizeof buf ? sizeof buf : (size_t)(n-offset);
            ok=!fseek(f,offset,SEEK_SET) && fread(buf,1,len,f)==len;
            if (ok) crc=crc32(crc,buf,len);
            long step=i<2 && offset>=1048576 ? 8388608 : (long)sizeof buf;
            if (n-offset<=step) break;
            offset+=step;
        }
        fclose(f);
        if (!ok) return 0;
    }
    return crc;
}

void pc_pack_close(void) {
    if (stream) fclose(stream);
    world_release(entries);
    entries=NULL; stream=NULL; count=0;
}

int pc_pack_open(gamefiles *files, const char *path) {
    pc_pack_close();
    stream=fopen(path,"rb");
    if (!stream) return 0;
    pc_pack_header h;
    if (fread(&h,sizeof h,1,stream)!=1 || h.magic!=PC_PACK_MAGIC ||
        h.version!=PC_PACK_VERSION || !h.count || h.count>250000 ||
        !h.source || h.source!=pc_source_id(files)) goto fail;
    size_t bytes=h.count*sizeof *entries;
    entries=world_records(h.count,sizeof *entries);
    if (!entries || fseek(stream,0,SEEK_END) ||
        (uint64_t)ftell(stream)!=(uint64_t)h.directory+bytes ||
        fseek(stream,h.directory,SEEK_SET) || fread(entries,1,bytes,stream)!=bytes ||
        crc32(0,(Bytef *)entries,bytes)!=h.checksum) goto fail;
    for (unsigned i=0;i<h.count;++i) {
        const pc_pack_entry *e=&entries[i];
        if ((i && entries[i-1].key>=e->key) || e->offset<sizeof h ||
            !e->size || e->size>PC_PACK_MAX || e->compressed>compressBound(e->size) ||
            (uint64_t)e->offset+e->compressed>h.directory) goto fail;
    }
    count=h.count;
    return 1;
fail:
    pc_pack_close();
    return 0;
}

const pc_pack_entry *pc_find(uint64_t key) {
    unsigned lo=0,hi=count;
    while (lo<hi) {
        unsigned mid=(lo+hi)/2;
        if (entries[mid].key<key) lo=mid+1;
        else hi=mid;
    }
    return lo<count && entries[lo].key==key ? entries+lo : NULL;
}

int pc_unpack(const pc_pack_entry *e, void *dst) {
    if (!e || !dst || fseek(stream,e->offset,SEEK_SET)) return 0;
    Bytef *data=world_records(1,e->compressed);
    uLongf size=e->size;
    int ok=data && fread(data,1,e->compressed,stream)==e->compressed &&
        uncompress(dst,&size,data,e->compressed)==Z_OK && size==e->size;
    world_release(data);
    return ok;
}

void *pc_unpack_alloc(const pc_pack_entry *e) {
    if (!e) return NULL;
    void *dst=world_records(1,e->size);
    if (pc_unpack(e,dst)) return dst;
    world_release(dst);
    return NULL;
}
