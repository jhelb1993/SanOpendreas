#pragma once
#include "game/checkpoint.h"
#include <GL/gl.h>

namespace pc_checkpoint {
using Vec=scm::Checkpoint::Vec;
inline void vertex(Vec v) { glVertex3f(v.x,v.z,-v.y); }
inline void quad(Vec a,Vec b,Vec c,Vec d) {
    vertex(a); vertex(b); vertex(c);
    vertex(a); vertex(c); vertex(d);
}

// CCheckpoint::Render and Update. Use untextured geometry on all backends.
inline void draw(const scm::Checkpoint& m,uint32_t now,Vec player,float yaw) {
    if (m.id<0) return;
    Vec center{m.x,m.y,m.z},f=m.forward();
    const float r=fminf(m.radius,100.f);
    const float dx=player.x-m.x,dy=player.y-m.y,dz=player.z-m.z;
    const float distance2=dx*dx+dy*dy;
    if (m.type==3 && distance2+dz*dz<=4*r*r) return;
    const float t=((now-m.created)%60000)*.001f;
    if (m.type==5) {
        float a=t*3.14159265f;
        f={f.x*cosf(a)-f.y*sinf(a),f.x*sinf(a)+f.y*cosf(a),f.z};
    } else if (m.type==7 || m.type==8) {
        if (distance2<r*r) center.z=fminf(center.z,player.z-.75f);
        else center.z+=(m.type==7 ? 1.f : -1.f)*sinf(t*3.14159265f);
    }
    const Vec right=(fabsf(f.z)>.99f ? Vec{1,0,0} : f.cross({0,0,1})).unit();
    const Vec up=right.cross(f).unit();
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBegin(GL_TRIANGLES);
    constexpr int segments=32;
    Vec prev{};
    for (int i=0;i<=segments;i++) {
        float a=i*(6.28318531f/segments);
        float x=cosf(a),y=sinf(a);
        Vec radial=m.type<3 ? Vec{x,y,0} : right*x+up*y;
        if (i && m.type<3) {
            Vec a0=center+prev*r,b0=center+radial*r;
            const Vec low{0,0,-1.f},high{0,0,1.2f};
            glColor4ub(255,36,32,88);
            quad(a0+low,b0+low,b0+high,a0+high);
            glColor4ub(255,62,44,180);
            quad(a0+high,b0+high,b0+Vec{0,0,1.09f},a0+Vec{0,0,1.09f});
        } else if (i) {
            const int count=m.type==6 ? 4 : 1;
            for (int j=count-1;j>=0;--j) {
                Vec pos=center+f*(j*.375f*(1-cosf(t*6.28318531f)));
                Vec a0=pos+prev*r,b0=pos+radial*r;
                glColor4ub(255,58,45,218-48*j);
                quad(a0,b0,pos+radial*(.84f*r),pos+prev*(.84f*r));
                quad(a0,b0,b0+f*(.07f*r),a0+f*(.07f*r));
            }
        }
        prev=radial;
    }
    if (m.type==0) {
        Vec base=center+Vec{0,0,2.f};
        float scale=fminf(r*.625f,3.f);
        Vec tip=base+f*scale;
        glColor4ub(255,64,64,255);
        Vec corners[]={right,up,right*(-1),up*(-1)};
        for (int i=0;i<4;i++) {
            Vec a=base+corners[i]*(scale*.45f),b=base+corners[(i+1)%4]*(scale*.45f);
            vertex(a); vertex(b); vertex(tip);
            vertex(a); vertex(b); vertex(base);
        }
    } else if (m.type==1) {
        const float tile=fminf(r,5.f)/6;
        Vec side{cosf(yaw)*tile,-sinf(yaw)*tile,0},top{0,0,tile};
        for (int y=0;y<4;y++) for (int x=0;x<6;x++) {
            Vec p=center+Vec{0,0,3}+side*(x-3)+top*(y-2);
            int shade=(x+y)%2 ? 255 : 16;
            glColor4ub(shade,shade,shade,255);
            quad(p,p+side,p+side+top,p+top);
        }
    }
    glEnd();
    glPopAttrib();
}
}
