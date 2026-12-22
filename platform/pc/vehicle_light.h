#pragma once
#include "game/timecycle.h"
#include "mesh_draw.h"
#include <math.h>

namespace pc_car {
// Approximate the vehicle environment map with the sky and horizon.
// All directions are in eye space, including for moving door atomics.
struct FinishLight {
    float up[3],sun[3],sky[3],day;
    void begin() {
        GLfloat view[16];
        glGetFloatv(GL_MODELVIEW_MATRIX,view);
        const auto* s=timecycle::vectorToSun();
        const auto& c=timecycle::current();
        day=timecycle::loaded() ? 1.f-timecycle::dayNightBalance() : 1.f;
        const unsigned char horizon[]={c.skyBotR,c.skyBotG,c.skyBotB};
        for (int i=0;i<3;i++) {
            up[i]=view[4+i];
            sun[i]=view[i]*s[0]+view[4+i]*s[2]-view[8+i]*s[1];
            sky[i]=.12f+day*.58f+horizon[i]*(.30f/255);
        }
    }
};
inline FinishLight finish{};

struct SurfaceLight {
    float up[3],sun[3],eye[3],eyeHeight;
    void transform() {
        GLfloat m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX,m);
        transform(m);
    }
    void transform(const float* m) {
        float inv=-1.f/sqrtf(.0001f+m[12]*m[12]+m[13]*m[13]+m[14]*m[14]);
        float v[]={m[12]*inv,m[13]*inv,m[14]*inv};
        eyeHeight=0;
        for (int i=0;i<3;i++) {
            eyeHeight+=v[i]*finish.up[i];
            const float* a=m+4*i;
            up[i]=a[0]*finish.up[0]+a[1]*finish.up[1]+a[2]*finish.up[2];
            sun[i]=a[0]*finish.sun[0]+a[1]*finish.sun[1]+a[2]*finish.sun[2];
            eye[i]=a[0]*v[0]+a[1]*v[1]+a[2]*v[2];
        }
    }
    struct Shading { float diffuse,shine; };
    Shading sample(const double* n) const {
        const float x=n[0],y=n[1],z=n[2];
        auto dot=[&](const float* a) { return x*a[0]+y*a[1]+z*a[2]; };
        float vertical=dot(up);
        float reflected=2*dot(eye)*vertical-eyeHeight;
        float band=fmaxf(0.f,1.f-fabsf(reflected-.48f)*2.15f);
        return {.70f+.16f*vertical+.18f*finish.day*fmaxf(0,dot(sun)),
                .034f+.28f*band*band+.07f*fmaxf(0,reflected)};
    }
    static void color(Shading shade,const unsigned char* rgb,const unsigned char* light,float alpha,bool pane,pc_mesh::Triangles* target=nullptr) {
        auto channel=[&](int i) {
            if (pane) return (.09f+shade.shine*.85f)*finish.sky[i];
            return rgb[i]*light[i]*(shade.diffuse/65025.f)+shade.shine*finish.sky[i];
        };
        if (target) target->color(channel(0),channel(1),channel(2),alpha);
        else glColor4f(channel(0),channel(1),channel(2),alpha);
    }
};
}
