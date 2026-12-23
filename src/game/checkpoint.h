#pragma once
#include <stdint.h>
#include <math.h>

namespace scm {
// CCheckpoint. World coordinates use Z up. Network and script ownership
// stay independent so deleting a racing checkpoint cannot free a script ID.
struct Checkpoint {
    int id=-1,type{};
    float x{},y{},z{},radius{},nextX{},nextY{},nextZ{};
    uint32_t created{};
    // Visual state only. Never move the server contact volume or the
    // destination vector used by SET_CHECKPOINT_HEADING (0996).
    uint32_t animationTick{};
    float heightOffset{};
    int velocityStep{};
    bool descending{},reverse{},recovering{};

    bool valid() const {
        return unsigned(type)<=8 && radius>0 && radius<10000 &&
            isfinite(x) && isfinite(y) && isfinite(z) &&
            isfinite(nextX) && isfinite(nextY) && isfinite(nextZ);
    }
    void move(float a,float b,float c) {
        nextX+=a-x; nextY+=b-y; nextZ+=c-z;
        x=a; y=b; z=c;
    }
    struct Vec {
        float x,y,z;
        Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
        Vec operator*(float s) const { return {x*s,y*s,z*s}; }
        Vec cross(Vec b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
        Vec unit() const {
            float length=sqrtf(x*x+y*y+z*z);
            return length>.0001f && isfinite(length) ? *this*(1.f/length) : Vec{0,1,0};
        }
    };
    // CCheckpoint::Update uses per-frame increments. Step at 25 Hz on
    // every target, independent of draw calls and frame skipping.
    void animate(uint32_t now,Vec player) {
        if (id<0 || (type!=7 && type!=8)) return;
        const uint32_t tick=(now-created)/40;
        if (!animationTick && type==8) descending=true;
        const float dx=player.x-x,dy=player.y-y;
        const float d2=dx*dx+dy*dy;
        if (tick-animationTick>8) animationTick=tick-8;
        while (animationTick!=tick) {
            ++animationTick;
            if (d2<radius*radius) descending=true;
            if (descending && d2>radius*radius) {
                descending=false;
                recovering=true;
                reverse=false;
                velocityStep=0;
            }
            if (descending) {
                const float floor=player.z-.75f-z;
                if (heightOffset>floor) heightOffset=fmaxf(floor,heightOffset-.1f);
            } else if (recovering) {
                // A server may keep the same ring alive across repeated
                // crossings. Ease back to the anchor before bobbing again.
                if (fabsf(heightOffset)<=.1f) {
                    heightOffset=0;
                    recovering=false;
                } else heightOffset+=heightOffset>0 ? -.1f : .1f;
            } else {
                if (velocityStep>10) reverse=true;
                if (velocityStep< -10) reverse=false;
                velocityStep+=reverse ? -1 : 1;
                heightOffset+=velocityStep*.02f;
            }
        }
    }
    Vec forward() const { return Vec{nextX-x,nextY-y,nextZ-z}.unit(); }
};
}
