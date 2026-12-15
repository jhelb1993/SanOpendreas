#pragma once
#include <stdint.h>

extern "C" {
void worldCompose(int32_t* rows, const int16_t* rotation, const int32_t* translation);
void worldPosition(const int16_t* vertex, const void* header, const int32_t* matrix,
                   int32_t* out, unsigned translateOnly);
int worldInFrustum(const void* camera, int dx, int dy, int dz, int radius);
int worldStripPair(int* indices, const uint16_t* next, int numVerts);
int worldStripNext(const uint16_t* face, unsigned a, unsigned b, unsigned numVerts);
void worldPackUV(int32_t* u, const int32_t* v, int32_t originU, int32_t originV, unsigned count);
// Low/high words return the signed U/V minima.
uint64_t worldTriangleUV(const int16_t (*uv)[2], const int* indices, int scaleU, int scaleV,
                     int32_t* u, int32_t* v);
}
