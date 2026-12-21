#pragma once
#include "pack.h"

struct Camera {
    float x=2495,y=15,z=1667,yaw=0,pitch=0;
};
struct Frame {
    unsigned reads{},models{},batches{},triangles{},textured{};
};
bool openWorld(const char* path);
Frame drawWorld(const Camera& camera);
void submit(const vw_place&,const Vertex*,const Batch&,const uint16_t*,const Record*,const void*);
void publish(void*,unsigned);

// Render-space wrappers around the shared SA collision solver.
bool openTerrain(const char* path);
bool streamTerrain(float x,float y,float z);
struct WallContact { float x=0,z=0; };
bool moveTerrain(float& x,float& y,float& z,float dx,float dz,float yaw,bool car,float lift=0,WallContact* wall=nullptr,bool bike=false);
float ground(float x,float y,float z);
float cameraClearance(float x,float y,float z,const Camera& goal);
