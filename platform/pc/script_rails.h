#pragma once

#include "game/train_stations.h"
#include "mem/mem.h"
#include "tools/portable/gamefiles.h"
#include "tools/portable/vehparse.h"
#include <math.h>
#include <stdlib.h>

namespace pc_car {
struct ScriptRails {
    struct Point {
        float x,y,z,d;
        float distance(const Point& b) const {
            return hypotf(hypotf(x-b.x,y-b.y),z-b.z);
        }
    };
    struct Track {
        Point* nodes{};
        unsigned count{};
        float length{};
        float wrap(float d) const {
            d=fmodf(d,length);
            return d<0 ? d+length : d;
        }
        Point at(float distance) const {
            float d=wrap(distance);
            unsigned i=0,end=count;
            while (end-i>1) {
                unsigned mid=(i+end)/2;
                if (nodes[mid].d<=d) i=mid;
                else end=mid;
            }
            const auto& a=nodes[i];
            const auto& b=nodes[(i+1)%count];
            float t=(d-a.d)/((end==count ? length : b.d)-a.d);
            return {a.x+t*(b.x-a.x),a.y+t*(b.y-a.y),a.z+t*(b.z-a.z),d};
        }
    } tracks[4]{};
    unsigned loaded{};
    void clear() {
        for (auto& t:tracks) if (t.nodes) mem::free(t.nodes);
        *this={};
    }
    // One optional track per loading step. Retain node indices for stations.
    bool loadStep(gamefiles& files) {
        static constexpr const char* paths[]={"data/paths/tracks.dat","data/paths/tracks2.dat",
                                             "data/paths/tracks3.dat","data/paths/tracks4.dat"};
        if (loaded==4) return true;
        unsigned index=loaded++;
        uint8_t* bytes=nullptr;
        size_t size=0,count=0;
        if (!gamefiles_read_file(&files,paths[index],&bytes,&size)) return false;
        vehpack_vec3* raw=nullptr;
        bool ok=vehparse_track((char*)bytes,size,&raw,&count);
        free(bytes);
        if (ok && count>=2 && count<=4096) {
            auto* p=static_cast<Point*>(mem::alloc(count*sizeof(Point),mem::TAG_WORLD));
            if (p) {
                for (unsigned i=0;i<count;i++) {
                    p[i]={float(raw[i].x),float(raw[i].y),float(raw[i].z),0};
                    if (i) p[i].d=p[i-1].d+p[i].distance(p[i-1]);
                }
                float length=p[count-1].d+p[count-1].distance(p[0]);
                if (isfinite(length) && length>0) tracks[index]={p,unsigned(count),length};
                else mem::free(p);
            }
        }
        free(raw);
        return false;
    }
    int nearest(float x,float y,float z,float& d) const {
        int track=-1;
        float best=1.e20f;
        for (int j=0;j<4;j++) {
            auto& t=tracks[j];
            for (unsigned i=0;i<t.count;i++) {
                auto& a=t.nodes[i];
                auto& b=t.nodes[(i+1)%t.count];
                float dx=b.x-a.x,dy=b.y-a.y,dz=b.z-a.z;
                float len2=dx*dx+dy*dy+dz*dz;
                if (len2<1.e-6f) continue;
                float u=((x-a.x)*dx+(y-a.y)*dy+(z-a.z)*dz)/len2;
                u=fmaxf(0,fminf(1,u));
                float ex=x-a.x-u*dx,ey=y-a.y-u*dy,ez=z-a.z-u*dz;
                float err=ex*ex+ey*ey+ez*ez;
                if (err<best) { track=j; best=err; d=t.wrap(a.d+u*sqrtf(len2)); }
            }
        }
        return track;
    }
};
}
