#pragma once
#include <GL/gl.h>

namespace pc_mesh {
// Ruzu distorts large immediate-mode actor and vehicle meshes. Switch
// uses the same bounded client arrays as Vita.
// Non-nested material batches on the render thread. vitaGL's immediate
// mode advances a fixed legacy pool by 96 bytes per vertex. Client arrays
// use the transient draw allocator and copy only the enabled attributes.
class Triangles {
#if defined(__vita__) || defined(__SWITCH__) || defined(PC_TEST_VITA_BATCH)
    static constexpr unsigned Capacity=3*512;
    alignas(16) inline static float positions[Capacity][3],coords[Capacity][2],colors[Capacity][4];
    unsigned count=0;
    bool textured,colored;
    void flush() {
        if (!count) return;
        glEnableClientState(GL_VERTEX_ARRAY);
        glVertexPointer(3,GL_FLOAT,0,positions);
        if (textured) {
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
            glTexCoordPointer(2,GL_FLOAT,0,coords);
        } else glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        if (colored) {
            glEnableClientState(GL_COLOR_ARRAY);
            glColorPointer(4,GL_FLOAT,0,colors);
        }
        glDrawArrays(GL_TRIANGLES,0,count);
        if (colored) glDisableClientState(GL_COLOR_ARRAY);
        if (textured) glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        count=0;
    }
public:
    explicit Triangles(bool texture,bool color=false) : textured(texture),colored(color) {}
    void end() { flush(); }
    void color(float r,float g,float b,float a) {
        auto* c=colors[count];
        c[0]=r; c[1]=g; c[2]=b; c[3]=a;
    }
    void uv(const double* p) { coords[count][0]=p[0]; coords[count][1]=p[1]; }
    void vertex(float x,float y,float z) {
        auto* p=positions[count++];
        p[0]=x; p[1]=y; p[2]=z;
        if (count==Capacity) flush();
    }
    template<class T> void vertex(const T* p) { vertex(p[0],p[1],p[2]); }
#else
public:
    explicit Triangles(bool,bool=false) { glBegin(GL_TRIANGLES); }
    void end() { glEnd(); }
    void color(float r,float g,float b,float a) { glColor4f(r,g,b,a); }
    void uv(const double* p) { glTexCoord2d(p[0],p[1]); }
    void vertex(float x,float y,float z) { glVertex3f(x,y,z); }
    void vertex(const double* p) { glVertex3dv(p); }
    void vertex(const float* p) { glVertex3fv(p); }
#endif
};
}
