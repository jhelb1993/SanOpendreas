#pragma once
#include <cmath>
#include <cstring>

float pc_text_width(const char*,float,unsigned);

namespace pc_mp_ui {
// Both menu atlases in hud.cpp draw quads 1.55 times the nominal size.
constexpr float GlyphHeight=1.55f;
inline float chatSize(float size,float spacing) {
    return fminf(size,(spacing-2)/GlyphHeight);
}
struct DeathLayout {
    float size,step,center,nameWidth,causeWidth;
    DeathLayout(float width,float height,float font) {
        size=fminf(font,height/30);
        step=ceilf(size*GlyphHeight)+5;
        const float available=width*.41f-16;
        causeWidth=fminf(available*.34f,8*size);
        nameWidth=(available-causeWidth)*.5f-6;
        center=width-16-available*.5f;
    }
    float fit(char (&out)[28],const char* name) const {
        unsigned n=0;
        while (name[n] && n<24) { out[n]=name[n]; ++n; }
        out[n]=0;
        float span=pc_text_width(out,size,n);
        if (span<=nameWidth) return span;
        const float dots=pc_text_width("...",size,3);
        while (n && span+dots>nameWidth) span-=pc_text_width(out+--n,size,1);
        memcpy(out+n,"...",4);
        return span+dots;
    }
};
}
