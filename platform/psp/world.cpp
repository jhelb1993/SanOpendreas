#include "clip.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <zlib.h>

namespace {
FILE* file;
vw_header header;
Record records[VW_LIMIT];
alignas(16) vw_place places[VW_PLACES+1];
constexpr unsigned Grid=64, Budget=8*1024*1024;
unsigned cells[Grid*Grid],nextPlace[VW_PLACES+1],covered[VW_PLACES+1];
int cell(float x) { return int(fminf(Grid-1,fmaxf(0,floorf(x/128)+Grid/2))); }

struct Entry { unsigned offset,stamp; };
Entry cache[VW_LIMIT];
uint16_t order[VW_LIMIT];
alignas(64) unsigned char arena[Budget];
unsigned frame,used,resident;
Frame stats;
// A fixed camera can reuse the sorted, clipped submissions until it moves.
// No arena or clipping scratch writes are permitted on the replay path.
struct Draw {
    const vw_place* place;
    const Vertex* points;
    Batch batch;
    const uint16_t* indices;
    const void* pixels;
};
Draw draws[1200];
Camera lastView;
bool complete;
unsigned readLimit;

bool validMesh(const unsigned char* data,unsigned size) {
    unsigned at=0;
    while (at<size) {
        if (size-at<sizeof(pc_geometry)) return false;
        auto g=reinterpret_cast<const pc_geometry*>(data+at);
        at+=sizeof *g;
        if (!g->vertices || g->vertices>(size-at)/sizeof(Vertex)) return false;
        at+=sizeof(Vertex)*g->vertices;
        for (unsigned i=0;i<g->batches;i++) {
            if (size-at<sizeof(Batch)) return false;
            auto b=reinterpret_cast<const Batch*>(data+at);
            at+=sizeof *b;
            if (b->texture>header.records || (b->texture && !records[b->texture].width) ||
                !b->count || b->count>65535 || b->count%3) return false;
            unsigned bytes=(b->count*2+3)&~3u;
            if (bytes>size-at) return false;
            auto indices=reinterpret_cast<const uint16_t*>(data+at);
            for (unsigned k=0;k<b->count;k++) if (indices[k]>=g->vertices) return false;
            at+=bytes;
        }
    }
    return at==size;
}

// The previous GU list has finished. Never move data during submission.
void compact() {
    unsigned keep=0;
    used=0;
    for (unsigned i=0;i<resident;i++) {
        unsigned id=order[i];
        Entry& e=cache[id];
        if (frame-e.stamp>2) { e={}; continue; }
        unsigned n=records[id].size;
        if (e.offset!=used) {
            memmove(arena+used,arena+e.offset,n);
            publish(arena+used,n);
        }
        order[keep++]=id;
        e.offset=used;
        used+=(n+63)&~63u;
    }
    resident=keep;
}

const unsigned char* load(unsigned id) {
    Entry& e=cache[id];
    if (!e.stamp) {
        auto& r=records[id];
        if (!r.size) return nullptr;
        if (stats.reads>=readLimit || r.size>Budget-used) {
            complete=false;
            return nullptr;
        }
        ++stats.reads;
        if (fseek(file,r.offset,SEEK_SET) || fread(arena+used,1,r.size,file)!=r.size ||
            (!r.width && !validMesh(arena+used,r.size))) {
            r.size=0;
            return nullptr;
        }
        publish(arena+used,r.size);
        order[resident++]=id;
        e.offset=used;
        used+=(r.size+63)&~63u;
    }
    e.stamp=frame;
    return arena+e.offset;
}

// Persistent until sceGuSync. Preserve the original indexed draw if the
// scratch budget is exhausted or every triangle is already inside.
alignas(64) Vertex clipped[12288];
unsigned clippedUsed;
unsigned char masks[65536];
guard::Frustum frustum;
void trim(const Vertex*& v,const uint16_t*& ids,Batch& b) {
    unsigned count=0;
    auto first=clipped+clippedUsed;
    bool changed=false;
    for (unsigned i=0;i<b.count;i+=3) {
        unsigned a=ids[i],d=ids[i+1],e=ids[i+2];
        unsigned bits=masks[a]|masks[d]|masks[e];
        if (!changed && !bits) continue;
        if (!changed) {
            if (clippedUsed+i>12288) return;
            for (;count<i;count++) first[count]=v[ids[count]];
            changed=true;
        }
        if (masks[a]&masks[d]&masks[e]) continue;
        if (clippedUsed+count+18>12288) return;
        if (bits) count+=frustum.clip(first+count,v[a],v[d],v[e],bits);
        else { first[count++]=v[a]; first[count++]=v[d]; first[count++]=v[e]; }
    }
    if (!changed) return;
    if (count) publish(first,count*sizeof(Vertex));
    clippedUsed+=(count+15)&~15u;
    v=first; ids=nullptr; b.count=count;
}

struct Candidate { unsigned index; float distance; };
Candidate candidates[VW_PLACES];
int compare(const void* a,const void* b) {
    auto& l=*static_cast<const Candidate*>(a);
    auto& r=*static_cast<const Candidate*>(b);
    return l.distance==r.distance ? int(l.index)-int(r.index) : l.distance<r.distance ? -1 : 1;
}
}

bool openWorld(const char* path) {
    file=fopen(path,"rb");
    auto& h=header;
    if (!file || fread(&h,sizeof h,1,file)!=1 || h.magic!=Magic || !h.records || h.records>=VW_LIMIT ||
        !h.places || h.places>VW_PLACES || h.directory<sizeof h) return false;
    unsigned a=h.records*sizeof(Record),b=h.places*sizeof(vw_place);
    if (fseek(file,0,SEEK_END) || uint64_t(ftell(file))!=uint64_t(h.directory)+a+b ||
        fseek(file,h.directory,SEEK_SET) || fread(records+1,1,a,file)!=a || fread(places+1,1,b,file)!=b ||
        crc32(crc32(0,(Bytef*)(records+1),a),(Bytef*)(places+1),b)!=h.checksum) return false;
    for (unsigned i=1;i<=h.records;i++) {
        const auto& r=records[i];
        if (!r.size) { if (r.width || r.height) return false; continue; }
        if (r.offset<sizeof h || r.offset%16 || uint64_t(r.offset)+r.size>h.directory ||
            r.size>VW_MAX || !std::isfinite(r.radius) || r.radius<0) return false;
        if ((r.width || r.height) && (!dimension(r.width) || !dimension(r.height) ||
            r.size!=2u*r.width*r.height)) return false;
    }
    for (unsigned i=1;i<=h.places;i++) {
        const auto& p=places[i];
        if (!p.mesh) continue;
        if (p.mesh>h.records || !records[p.mesh].size || records[p.mesh].width || p.parent>h.places) return false;
        for (float x:p.matrix) if (!std::isfinite(x)) return false;
        const unsigned k=cell(p.matrix[12])+Grid*cell(p.matrix[14]);
        nextPlace[i]=cells[k];
        cells[k]=i;
    }
    return true;
}

Frame drawWorld(const Camera& c) {
    if (complete && c.x==lastView.x && c.y==lastView.y && c.z==lastView.z &&
        c.yaw==lastView.yaw && c.pitch==lastView.pitch) {
        stats.reads=0;
        for (unsigned i=0;i<stats.batches;i++) {
            auto& d=draws[i];
            submit(*d.place,d.points,d.batch,d.indices,records+d.batch.texture,d.pixels);
        }
        return stats;
    }
    // Limit I/O bursts while turning. Fill a cold view faster while stationary.
    readLimit=frame && (c.yaw!=lastView.yaw || c.pitch!=lastView.pitch) ? 6 : 16;
    lastView=c;
    complete=true;
    ++frame;
    stats={};
    clippedUsed=0;
    if (used>Budget-VW_MAX) compact();
    const float sx=sinf(c.yaw),cz=cosf(c.yaw),sp=sinf(c.pitch),cp=cosf(c.pitch);
    unsigned count=0;
    for (int z=cell(c.z-320);z<=cell(c.z+320);z++)
        for (int x=cell(c.x-320);x<=cell(c.x+320);x++)
            for (unsigned i=cells[x+Grid*z];i;i=nextPlace[i]) {
                const auto& p=places[i];
                const float dx=p.matrix[12]-c.x,dy=p.matrix[13]-c.y,dz=p.matrix[14]-c.z;
                float d=dx*dx+dy*dy+dz*dz;
                const float r=records[p.mesh].radius;
                const float f=(dx*sx-dz*cz)*cp+dy*sp;
                if (d>320*320 || f < -r || fabsf(dx*cz+dz*sx)>f*1.1f+r*1.5f ||
                    fabsf(dy*cp-(dx*sx-dz*cz)*sp)>f*.62f+r*1.2f) continue;
                if (p.parent && places[p.parent].mesh) {
                    float range=fminf(145,places[p.parent].range);
                    if (d>range*range) continue;
                } else if (p.range<=0 && d>(145+r)*(145+r)) continue;
                candidates[count++]={i,d+(p.range>0 ? 110000.f : 0.f)};
            }
    qsort(candidates,count,sizeof(Candidate),compare);
    for (unsigned k=0;k<count;k++) {
        unsigned i=candidates[k].index;
        if (covered[i]==frame) continue;
        const auto& p=places[i];
        const auto* ptr=load(p.mesh);
        if (!ptr) continue;
        const auto* end=ptr+records[p.mesh].size;
        if (p.parent) covered[p.parent]=frame;
        ++stats.models;
        const float* m=p.matrix;
        float depth=((m[12]-c.x)*sx-(m[14]-c.z)*cz)*cp+(m[13]-c.y)*sp;
        bool nearMesh=depth<records[p.mesh].radius*1.04f+.36f;
        if (nearMesh) frustum.set(c,m,sx,cz,sp,cp);
        while (ptr<end) {
            auto g=reinterpret_cast<const pc_geometry*>(ptr);
            auto vertices=reinterpret_cast<const Vertex*>(g+1);
            ptr=reinterpret_cast<const unsigned char*>(vertices+g->vertices);
            if (nearMesh) for (unsigned n=0;n<g->vertices;n++) masks[n]=frustum.mask(vertices[n]);
            for (unsigned j=0;j<g->batches;j++) {
                auto b=reinterpret_cast<const Batch*>(ptr);
                if (stats.batches>=1200 || stats.triangles+b->count/3>55000) return stats;
                auto pixels=b->texture ? load(b->texture) : nullptr;
                auto indices=reinterpret_cast<const uint16_t*>(b+1);
                ptr+=sizeof(Batch)+((b->count*2+3)&~3u);
                Batch draw=*b;
                auto points=vertices;
                if (nearMesh) trim(points,indices,draw);
                if (!draw.count) continue;
                if (stats.triangles+draw.count/3>55000) return stats;
                draws[stats.batches]={&p,points,draw,indices,pixels};
                submit(p,points,draw,indices,records+b->texture,pixels);
                ++stats.batches;
                stats.textured+=pixels!=nullptr;
                stats.triangles+=draw.count/3;
            }
        }
    }
    return stats;
}
