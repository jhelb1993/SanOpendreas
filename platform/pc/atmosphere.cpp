#include "platform/pc/atmosphere.h"
#include "platform/pc/ground_light.h"
#include "game/timecycle.h"
#include "game/weather.h"
#include "platform/uptime.h"
extern "C" {
#include "tools/portable/txd.h"
}
#include <GL/gl.h>
#include <math.h>
#include <stdlib.h>
#include <strings.h>

namespace {
struct Sprite {
    const char* name;
    unsigned id{};
    uint8_t* pixels{};
    uint16_t width{},height{};
};
Sprite cloud{"cloudmasked"},wisps{"cloudhigh"},glow{"coronastar"},moon{"coronamoon"};
Sprite ground[]={{"shad_car"},{"shad_ped"},{"shad_exp"},{"shad_heli"},
                 {"headlight"},{"bloodpool_64"},{"shad_bike"},{"headlight1"}};
Sprite* sprites[]={&cloud,&wisps,&glow,&moon,&ground[0],&ground[1],&ground[2],
                   &ground[3],&ground[4],&ground[5],&ground[6],&ground[7]};

// Keep the sky and weather passes outside the world and HUD matrices.
struct Screen {
    explicit Screen(float aspect) {
        glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_DEPTH_BUFFER_BIT);
        glDisable(GL_DEPTH_TEST);
        glDepthMask(GL_FALSE);
        glDisable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION);
        glPushMatrix();
#ifndef __3DS__
        glLoadIdentity();
#endif
        glOrtho(-aspect,aspect,-1,1,-1,1);
        glMatrixMode(GL_MODELVIEW);
        glPushMatrix();
        glLoadIdentity();
    }
    ~Screen() {
        glPopMatrix();
        glMatrixMode(GL_PROJECTION);
        glPopMatrix();
        glMatrixMode(GL_MODELVIEW);
        glPopAttrib();
    }
};
void quad(float x,float y,float w,float h) {
    glTexCoord2f(0,1); glVertex2f(x-w,y-h);
    glTexCoord2f(1,1); glVertex2f(x+w,y-h);
    glTexCoord2f(1,0); glVertex2f(x+w,y+h);
    glTexCoord2f(0,0); glVertex2f(x-w,y+h);
}
float fract(float a) { return a-floorf(a); }
float clamp(float a) { return fminf(1,fmaxf(0,a)); }
struct Sky {
    float sy,cy,sp,cp,halfHeight,aspect;
    bool project(float east,float north,float up,float& x,float& y,float& scale) const {
        float f=east*sy+north*cy;
        float depth=f*cp-up*sp;
        if (depth<.15f) return false;
        scale=1.f/(depth*halfHeight);
        x=(east*cy-north*sy)*scale;
        y=(f*sp+up*cp)*scale;
        return fabsf(x)<aspect+1 && fabsf(y)<2;
    }
};
void disc(float x,float y,float r) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x,y);
    for (int i=0;i<=20;i++) glVertex2f(x+r*cosf(i*.31415927f),y+r*sinf(i*.31415927f));
    glEnd();
}
}

unsigned pc_ground::texture(Mask mask) {
    return mask>=Car && mask<=Single ? ground[mask-1].id : 0;
}

bool pc_ground::stamp(Mask mask,const col::Hit& floor,float heading,float width,float length,
                      float r,float g,float b,float opacity) {
    const unsigned tex=texture(mask);
    if (!tex || floor.nz<.65f || opacity<=0) return false;
    const float s=sinf(heading),c=cosf(heading);
    const bool additive=mask==Explosion || mask==Headlights || mask==Single;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,tex);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glColor4f(r,g,b,opacity);
    glBegin(GL_TRIANGLE_FAN);
    auto corner=[&](float x,float y) {
        float dx=c*x*width-s*y*length,dy=s*x*width+c*y*length;
        float z=floor.z+.028f-(floor.nx*dx+floor.ny*dy)/floor.nz;
        glTexCoord2f(.5f+x*.49f,.5f-y*.49f);
        glVertex3f(floor.x+dx,z,-floor.y-dy);
    };
    corner(-1,-1); corner(1,-1); corner(1,1); corner(-1,1);
    glEnd();
    glDepthMask(GL_TRUE);
    if (additive) glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
    return true;
}

// World loading precedes GL context creation on Linux. Decode now and
// defer only the small texture uploads until the first sky pass.
void pc_sky_open(gamefiles* files) {
    uint8_t* data=nullptr;
    size_t length=0;
    if (!gamefiles_read_file(files,"models/particle.txd",&data,&length)) return;
    txd_texture t{};
    for (unsigned i=0;txd_get(data,length,i,&t);i++) {
        for (Sprite* s:sprites) {
            if (s->pixels || strcasecmp(s->name,t.name) || t.width>256 || t.height>256) continue;
            if (!txd_decode(&t,0,&s->pixels,&s->width,&s->height)) continue;
            // Shadow masks store coverage in alpha and black in RGB.
            // White makes scripted colours possible without changing coverage.
            if (s==&ground[0] || s==&ground[1] || s==&ground[3] || s==&ground[6])
                for (unsigned j=0;j<unsigned(s->width)*s->height;j++)
                    s->pixels[4*j]=s->pixels[4*j+1]=s->pixels[4*j+2]=255;
        }
    }
    free(data);
}
void pc_sky_close() {
    for (Sprite* s:sprites) {
        if (s->id) glDeleteTextures(1,&s->id);
        free(s->pixels);
        *s=Sprite{s->name};
    }
}

void pc_sky_draw(float yaw,float pitch,float halfHeight,float aspect,int low,float roll) {
    if (!timecycle::loaded()) return;
    Screen screen(aspect);
    if (roll) glRotatef(roll,0,0,1);
    for (Sprite* s:sprites) if (s->pixels) {
        glGenTextures(1,&s->id);
        glBindTexture(GL_TEXTURE_2D,s->id);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,s->width,s->height,0,GL_RGBA,GL_UNSIGNED_BYTE,s->pixels);
        free(s->pixels);
        s->pixels=nullptr;
    }
    const auto& c=timecycle::current();
    const auto& w=weather::g;
    Sky sky{sinf(yaw),cosf(yaw),sinf(pitch),cosf(pitch),halfHeight,aspect};
    float x,y,k;
    const float clear=clamp(1-.8f*w.cloudCoverage-w.foggyness-w.sandstorm);
    const float night=timecycle::dayNightBalance();
    const float seconds=uptime::milliseconds()*.001f;
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    if (night*clear>.02f) {
        glColor4f(.8f,.85f,1,.75f*night*clear);
        glBegin(GL_QUADS);
        for (int i=0;i<(low ? 70 : 180);i++) {
            float a=i*2.39996f;
            if (sky.project(sinf(a),cosf(a),.12f+1.6f*fract(i*.75487f),x,y,k))
                quad(x,y,.0024f,.0024f);
        }
        glEnd();
        if (moon.id && sky.project(0,-1,.35f,x,y,k)) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,moon.id);
            glColor4f(1,.98f,.86f,night*clear);
            glBegin(GL_QUADS);
            quad(x,y,.065f*k,.065f*k);
            glEnd();
            glDisable(GL_TEXTURE_2D);
        }
    }
    const float* sun=timecycle::vectorToSun();
    if (sun[2]>0 && clear>0 && sky.project(sun[0],sun[1],sun[2],x,y,k)) {
        float radius=k*(.016f+c.sunSize*.0007f);
        float alpha=clear*clamp(sun[2]*22);
        if (glow.id) {
            glEnable(GL_TEXTURE_2D);
            glBindTexture(GL_TEXTURE_2D,glow.id);
            glColor4ub(c.sunCoronaR,c.sunCoronaG,c.sunCoronaB,static_cast<unsigned char>(alpha*220));
            glBegin(GL_QUADS);
            quad(x,y,9*radius,9*radius);
            float sunset=clamp(1-sun[2]*3);
            if (sunset>0) {
                glColor4f(1,.35f,.06f,sunset*alpha*.74f);
                quad(x,y,1.25f,.52f);
            }
            glEnd();
            glDisable(GL_TEXTURE_2D);
        }
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        glColor4ub(c.sunCoreR,c.sunCoreG,c.sunCoreB,static_cast<unsigned char>(alpha*255));
        disc(x,y,radius);
    }
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_TEXTURE_2D);
    for (int layer=0;layer<2;layer++) {
        unsigned texture=layer ? cloud.id : wisps.id;
        if (!texture || (low && !layer)) continue;
        glBindTexture(GL_TEXTURE_2D,texture);
        float opacity=clamp(c.cloudAlpha/255.f+.45f*w.cloudCoverage)*(1-.65f*w.foggyness);
        // Rain and fog tracks set the cloud base to black. Atmospheric
        // scattering still contributes some horizon light to distant clouds.
        float haze=.55f+.4f*w.foggyness;
        auto base=[&](int bottom,int horizon) { return (bottom+(horizon-bottom)*haze)/255.f; };
        if (layer) glColor4f(base(c.fluffyR,c.skyBotR),base(c.fluffyG,c.skyBotG),
                            base(c.fluffyB,c.skyBotB),opacity*.81f);
        else glColor4f(c.lowCloudR/255.f,c.lowCloudG/255.f,c.lowCloudB/255.f,opacity*.6f);
        glBegin(GL_QUADS);
        int count=layer ? 18 : 11;
        for (int i=0;i<count;i++) {
            float a=i*6.2831853f/count+seconds*(layer ? .004f : .002f);
            float altitude=(layer ? .08f : .4f)+.42f*fract(i*.618f);
            if (sky.project(sinf(a),cosf(a),altitude,x,y,k))
                quad(x,y,k*(.24f+.12f*fract(i*.37f)),k*(layer ? .085f : .18f));
        }
        glEnd();
    }
}

void pc_weather_overlay(float yaw,float aspect,int low) {
    if (!timecycle::loaded()) return;
    Screen screen(aspect);
    const auto& c=timecycle::current();
    const auto& w=weather::g;
    auto tint=[&](float r,float g,float b,float a) {
        if (a<=0) return;
        glColor4f(r,g,b,clamp(a));
        glBegin(GL_QUADS);
        quad(0,0,aspect,1);
        glEnd();
    };
    // CPostEffects colour pass. Use small blended contributions without
    // copying the framebuffer or affecting the following HUD.
    tint(c.postFx1R/255.f,c.postFx1G/255.f,c.postFx1B/255.f,c.postFx1A/255.f*.085f);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE);
    tint(c.postFx2R/255.f,c.postFx2G/255.f,c.postFx2B/255.f,c.postFx2A/255.f*.12f);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    tint(.98f,.66f,.31f,w.sandstorm*.32f);
    if (w.lightningFlash) tint(.85f,.91f,1,.31f);
    if (w.rain>.01f || w.sandstorm>.01f) {
        // Independent, repeatable phases avoid rows of drops converging
        // during long sessions. Never consume the gameplay RNG.
        uint32_t seed=0x4ec1d93u;
        auto random=[&]() {
            seed^=seed<<13;
            seed^=seed>>17;
            seed^=seed<<5;
            return (seed>>8)*(1.f/16777216.f);
        };
        float t=uptime::milliseconds()*.001f;
        float drift=.65f*(w.windDir[0]*cosf(yaw)-w.windDir[1]*sinf(yaw));
        int count=int((low ? 80 : 190)*w.rain);
        glColor4f(.78f,.87f,1,.38f);
        glBegin(GL_QUADS);
        for (int i=0;i<count;i++) {
            float speed=1.35f+random();
            float h=.026f*speed;
            float y=1.1f-2.2f*fract(random()+t*speed);
            float x=aspect*2.2f*(random()-.5f)-y*drift;
            glVertex2f(x,y); glVertex2f(x+.004f,y);
            glVertex2f(x+.004f+drift*h,y-h); glVertex2f(x+drift*h,y-h);
        }
        glEnd();
        if (w.sandstorm>.01f) {
            seed=0x3f6a51u;
            glColor4f(.85f,.72f,.48f,.36f);
            glBegin(GL_QUADS);
            for (int i=0;i<int((low ? 40 : 110)*w.sandstorm);i++) {
                float speed=.32f+.45f*random();
                float x=aspect*2.1f*(fract(random()+t*speed)-.5f);
                float y=2*random()-1+.04f*sinf(t*speed*6);
                quad(x,y,.012f*speed,.003f);
            }
            glEnd();
        }
    }
}
