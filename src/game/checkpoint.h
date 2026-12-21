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
    Vec forward() const { return Vec{nextX-x,nextY-y,nextZ-z}.unit(); }
};
}
