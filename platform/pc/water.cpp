extern "C" {
#include "platform/pc/world_view.h"
#include "tools/portable/vehparse.h"
}
#include "game/timecycle.h"
#include "mem/mem.h"
#include "game/vehicledata.h"
#include "game/waterlevel.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include <GL/gl.h>
#include <math.h>
#include <stdlib.h>

// Feed CWaterLevel the same metre / centimetre units as the DVEH reader.
// The parsed table exists only during initialization.
namespace {
vehparse_water_entry* rows;
size_t rowCount;
GLuint ripples;

// A tile of periodic wave interference with a manually filtered mip chain.
// World-space UVs keep adjacent triangles and the outer sea continuous.
void makeRipples() {
    constexpr int side=128;
    mem::Scratch scratch;
    auto* tile=(uint8_t*)scratch.alloc(side*side);
    if (!tile) return;
    for (int y=0;y<side;y++) for (int x=0;x<side;x++) {
        float u=x*(6.2831853f/side),v=y*(6.2831853f/side);
        float a=sinf(7*v+2*u+2*sinf(3*u-v));
        float b=sinf(15*v-3*u+3*sinf(2*u+v));
        float c=sinf(24*v+4*u+2*sinf(5*u-2*v));
        tile[y*side+x]=uint8_t(212+17*a+14*b+11*c);
    }
    glGenTextures(1,&ripples);
    glBindTexture(GL_TEXTURE_2D,ripples);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
#ifndef __vita__
    GLint alignment;
    glGetIntegerv(GL_UNPACK_ALIGNMENT,&alignment);
    glPixelStorei(GL_UNPACK_ALIGNMENT,1);
#endif
    for (int n=side,level=0;n;n/=2,level++) {
        glTexImage2D(GL_TEXTURE_2D,level,GL_LUMINANCE,n,n,0,GL_LUMINANCE,GL_UNSIGNED_BYTE,tile);
        for (int y=0;y<n/2;y++) for (int x=0;x<n/2;x++) {
            const auto* a=tile+y*2*n+x*2;
            tile[y*(n/2)+x]=(a[0]+a[1]+a[n]+a[n+1]+2)/4;
        }
    }
#ifndef __vita__
    glPixelStorei(GL_UNPACK_ALIGNMENT,alignment);
#endif
}
}

namespace vehdata {
bool ready() { return rows!=nullptr; }
int waterCount() { return int(rowCount); }
bool readWater(WaterPolygon* out,int count) {
    if (!rows || count!=int(rowCount)) return false;
    for (int i=0;i<count;i++) {
        auto& poly=out[i];
        const auto& row=rows[i];
        poly.numVerts=row.count;
        poly.flags=row.flags;
        poly.pad=0;
        for (int j=0;j<4;j++) {
            const auto& v=row.vertices[j<row.count ? j : row.count-1];
            if (!(fabs(v.x)<=32767 && fabs(v.y)<=32767 && fabs(v.z)<=327.67)) return false;
            poly.x[j]=int16_t(nearbyint(v.x));
            poly.y[j]=int16_t(nearbyint(v.y));
            poly.z[j]=int16_t(nearbyint(v.z*100));
        }
    }
    return true;
}
}

extern "C" void pc_water_open(gamefiles* files) {
    uint8_t* bytes=nullptr;
    size_t size=0;
    if (!gamefiles_read_file(files,"data/water.dat",&bytes,&size)) return;
    if (vehparse_water((const char*)bytes,size,&rows,&rowCount) && rowCount<=65535) {
        // The exterior omits invisible areas and high interior pools outside
        // the signed centimetre range of the shared water table.
        size_t used=0;
        for (size_t i=0;i<rowCount;i++) {
            bool visible=(rows[i].flags&1)!=0;
            for (unsigned j=0;j<rows[i].count;j++)
                if (fabs(rows[i].vertices[j].z)>327.67) visible=false;
            if (visible) rows[used++]=rows[i];
        }
        rowCount=used;
        water::available();
    }
    free(bytes);
    free(rows);
    rows=nullptr;
    rowCount=0;
}

extern "C" void pc_water_close() {
    if (ripples) glDeleteTextures(1,&ripples);
    ripples=0;
    water::shutdown();
}

extern "C" void pc_water_draw(const pc_world_view* view) {
    int count=0;
    const auto* polys=water::polygons(count);
    if (!count) return;
    const auto* bounds=water::bounds();
    const auto& c=timecycle::current();
    const float r=view->view_range;
    const float x=view->x,y=view->y;
    if (!ripples) makeRipples();
    if (ripples) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D,ripples);
    } else glDisable(GL_TEXTURE_2D);
    const float phase=(view->clock.minute+view->clock_fraction)/30.f;
    auto vertex=[phase](float x,float y,float z) {
        glTexCoord2f(x/16.f+phase,y/14.f-phase);
        glVertex3f(x,z,-y);
    };
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    if (timecycle::loaded()) glColor4ub(c.waterR,c.waterG,c.waterB,c.waterA);
    else glColor4ub(50,105,135,175);
    glBegin(GL_TRIANGLES);
    for (int i=0;i<count;i++) {
        const auto& p=polys[i];
        const auto& b=bounds[i];
        if (!(p.flags&1) || b.x0>x+r || b.x1<x-r || b.y0>y+r || b.y1<y-r) continue;
        constexpr int order[]={0,1,2,2,1,3};
        for (int j=0;j<(p.numVerts==4 ? 6 : 3);j++) {
            int k=order[j];
            vertex(p.x[k],p.y[k],p.z[k]*.01f);
        }
    }
    glEnd();
    // CWaterLevel treats the exterior of the map square as open sea.
    auto sea=[&vertex](float left,float bottom,float right,float top) {
        if (left>=right || bottom>=top) return;
        vertex(left,bottom,0); vertex(right,bottom,0);
        vertex(right,top,0); vertex(left,top,0);
    };
    glBegin(GL_QUADS);
    sea(x-r,y-r,fminf(x+r,-3000),y+r);
    sea(fmaxf(x-r,3000),y-r,x+r,y+r);
    sea(fmaxf(x-r,-3000),y-r,fminf(x+r,3000),fminf(y+r,-3000));
    sea(fmaxf(x-r,-3000),fmaxf(y-r,3000),fminf(x+r,3000),y+r);
    glEnd();
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}
