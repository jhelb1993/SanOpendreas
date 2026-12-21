#pragma once
#include "world.h"
#include <cmath>

// The GE can discard a whole triangle when a projected corner exceeds
// the hardware coordinate range. Clip in model space, keeping UVs affine
// along each edge until the GE performs perspective division.
namespace guard {
struct Plane {
    float x,y,z,w;
    float at(const Vertex& v) const { return x*v.x+y*v.y+z*v.z+w; }
};
struct Frustum {
    Plane planes[5];
    void set(const Camera& c,const float* m,float sx,float cz,float sp,float cp) {
        float right[4],up[4],forward[4];
        for (int i=0;i<4;i++) {
            float x=m[4*i]-(i==3 ? c.x : 0),y=m[4*i+1]-(i==3 ? c.y : 0),z=m[4*i+2]-(i==3 ? c.z : 0);
            right[i]=x*cz+z*sx;
            up[i]=y*cp-(x*sx-z*cz)*sp;
            forward[i]=(x*sx-z*cz)*cp+y*sp;
        }
        planes[0]={forward[0],forward[1],forward[2],forward[3]-.351f};
        for (int i=1;i<5;i++) {
            auto side=i<=2 ? right : up;
            float sign=i%2 ? 1 : -1;
            planes[i]={forward[0]*4+sign*side[0],forward[1]*4+sign*side[1],
                       forward[2]*4+sign*side[2],forward[3]*4+sign*side[3]};
        }
    }
    unsigned mask(const Vertex& v) const {
        unsigned bits=0;
        for (int i=0;i<5;i++) if (planes[i].at(v)<0) bits|=1u<<i;
        return bits;
    }
    unsigned clip(Vertex* out,const Vertex& a,const Vertex& b,const Vertex& c,unsigned mask) const {
        Vertex tmp[2][8];
        tmp[0][0]=a; tmp[0][1]=b; tmp[0][2]=c;
        unsigned n=3,src=0;
        for (int i=0;i<5 && n>=3;i++) if (mask&(1u<<i)) {
            const auto& p=planes[i];
            auto input=tmp[src],dest=tmp[src^1];
            unsigned count=0;
            Vertex u=input[n-1];
            float d=p.at(u);
            for (unsigned j=0;j<n;j++) {
                const auto& v=input[j];
                float e=p.at(v);
                if ((d<0)!=(e<0)) {
                    float t=d/(d-e);
                    dest[count++]={u.u+t*(v.u-u.u),u.v+t*(v.v-u.v),u.x+t*(v.x-u.x),
                                   u.y+t*(v.y-u.y),u.z+t*(v.z-u.z)};
                }
                if (e>=0) dest[count++]=v;
                u=v; d=e;
            }
            src^=1;
            n=count;
        }
        unsigned count=0;
        for (unsigned i=2;i<n;i++) {
            out[count++]=tmp[src][0]; out[count++]=tmp[src][i-1]; out[count++]=tmp[src][i];
        }
        return count;
    }
};
}
