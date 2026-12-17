#include "platform/pc/tyre_effects.h"
#include "game/skidmarks.h"
#include "platform/uptime.h"
#include <GL/gl.h>
#include <math.h>

namespace skid {
bool enabled() { return true; }
}

namespace pc_car::tyres {
namespace {
struct Puff {
    float x,y,z,strength,dx,dy;
    int life;
};
Puff smoke[48];
unsigned cursor,frame;
bool reduced;
float peak,gain;

void marks() {
    const auto now=uptime::milliseconds();
    int drawn=0;
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(-1,-1);
    for (int i=0;i<skid::MAX_MARKS;i++) {
        const auto& m=skid::marks()[i];
        if (!m.state || !m.numParts) continue;
        float alpha=.62f;
        if (m.state==skid::DISAPPEARING && now>m.fadeMs)
            alpha*=now>=m.goneMs ? 0.f : float(m.goneMs-now)/(m.goneMs-m.fadeMs);
        if (m.type==skid::SANDY) glColor4f(.48f,.36f,.21f,alpha);
        else if (m.type==skid::MUDDY) glColor4f(.21f,.135f,.08f,alpha);
        else glColor4f(.04f,.035f,.03f,alpha);
        glBegin(GL_QUAD_STRIP);
        for (int j=0;j<=m.numParts;j++) {
            const float* p=m.pos[j];
            const float* d=m.dir[j];
            glVertex3f(p[0]-d[0],p[2]+.012f,-p[1]+d[1]);
            glVertex3f(p[0]+d[0],p[2]+.012f,-p[1]-d[1]);
        }
        glEnd();
        drawn+=m.numParts;
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
    skid::reportDrawnPolys(drawn);
}
}

void close() {
    peak=gain=0;
    cursor=frame=0;
    for (auto& p:smoke) p={};
    skid::clear();
    skid::reportDrawnPolys(0);
}

float volume() { return gain; }
int smokeCount() {
    int count=0;
    for (const auto& p:smoke) if (p.life) ++count;
    return count;
}

void slip(float x,float y,float z,float intensity,float heading,float side) {
    peak=fmaxf(peak,intensity);
    if (intensity<.2f || frame%(reduced ? 6 : 3)) return;
    // Tyre smoke escapes the wheel arch outwards and trails behind it.
    const float spread=side*(.022f+.015f*intensity);
    const float back=.035f+.025f*intensity;
    const float s=sinf(heading),c=cosf(heading);
    smoke[cursor++%48]={x,y,z+.09f,intensity,spread*c+back*s,spread*s-back*c,36};
}

void tick(bool lowEnd) {
    reduced=lowEnd;
    ++frame;
    skid::update();
    for (auto& p:smoke) if (p.life) {
        --p.life;
        p.z+=.019f;
        p.x+=p.dx;
        p.y+=p.dy;
        p.dx*=.98f;
        p.dy*=.98f;
    }
    gain+=(peak-gain)*(peak>gain ? .45f : .22f);
    if (!peak && gain<.001f) gain=0;
    peak=0;
}

void draw() {
    if (!skid::active() && !smokeCount()) return;
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT|GL_CURRENT_BIT|GL_POLYGON_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    marks();
    if (smokeCount()) {
        float m[16];
        glGetFloatv(GL_MODELVIEW_MATRIX,m);
        for (const auto& p:smoke) if (p.life) {
            float t=p.life/36.f,r=.16f+.59f*(1-t);
            glBegin(GL_TRIANGLE_FAN);
            glColor4f(.86f,.86f,.87f,.43f*t*p.strength);
            glVertex3f(p.x,p.z,-p.y);
            glColor4f(.78f,.78f,.8f,0);
            for (int j=0;j<=10;j++) {
                float a=j*.62831853f,x=r*cosf(a),y=r*sinf(a);
                glVertex3f(p.x+x*m[0]+y*m[1],p.z+x*m[4]+y*m[5],-p.y+x*m[8]+y*m[9]);
            }
            glEnd();
        }
    }
    glPopAttrib();
}
}
