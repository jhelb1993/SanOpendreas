#pragma once
#include "platform/vita/world_pack.h"

// SPW1. Same directory and placement numbering as world.vw. Unused records
// have zero size. Payloads are uncompressed and aligned for the GE.
constexpr unsigned Magic=0x31575053;
struct Record {
    uint32_t offset,size;
    float radius;
    uint16_t width,height;
};
struct Vertex { float u,v,x,y,z; };
struct Batch { uint32_t count,texture,colour; };
static_assert(sizeof(vw_place)==96 && sizeof(Record)==16 && sizeof(Vertex)==20 && sizeof(Batch)==12);
inline bool dimension(unsigned n) { return n>=8 && n<=64 && !(n&(n-1)); }
