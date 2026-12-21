#include "world.h"
#include "platform/nds/assets/ds_formats.h"
#include "game/collision.h"
#include "game/collision_types.h"
#include "game/world.h"
#include "game/scm_host.h"
#include "mem/mem.h"
#include "platform/collision_source.h"
#include <cmath>
#include <cstdio>

namespace {
FILE* file;
long length;
ds::WorldHeader header;
ds::WorldSector* grid;
world::Instance* instances;
world::Stats counts;
bool readAt(unsigned offset,void* out,size_t size) {
    return uint64_t(offset)+size<=uint64_t(length) && !fseek(file,offset,SEEK_SET) && fread(out,1,size,file)==size;
}
}

bool openTerrain(const char* path) {
    file=fopen(path,"rb");
    if (!file || fseek(file,0,SEEK_END) || (length=ftell(file))<=0 || !readAt(0,&header,sizeof header)) return false;
    auto& h=header;
    if (h.magic!=DS_FOURCC('D','W','L','D') || (h.version!=6 && h.version!=7) ||
        h.sectorSize!=50 || !h.numModels || !h.gridW || !h.gridH || h.gridW>256 || h.gridH>256 ||
        !h.numInstances || h.numInstances>100000) return false;
    static_assert(sizeof(world::Instance)==sizeof(ds::WorldInstance));
    const unsigned cells=h.gridW*h.gridH;
    grid=static_cast<ds::WorldSector*>(mem::alloc(cells*sizeof(*grid),mem::TAG_WORLD));
    instances=static_cast<world::Instance*>(mem::alloc(h.numInstances*sizeof(*instances),mem::TAG_WORLD));
    if (!grid || !instances || !readAt(h.sectorsOffset,grid,cells*sizeof(*grid)) ||
        !readAt(h.instancesOffset,instances,h.numInstances*sizeof(*instances))) return false;
    for (unsigned i=0;i<cells;i++)
        if (grid[i].first>h.numInstances || grid[i].count>h.numInstances-grid[i].first) return false;
    for (unsigned i=0;i<h.numInstances;i++) {
        auto& in=instances[i];
        if (in.model>=h.numModels) return false;
        // Match the PC and 3DS grid convention. Positions stay in SA coordinates.
        for (int k=0;k<9;k+=3) {
            auto y=in.m[k+1];
            in.m[k+1]=in.m[k+2];
            in.m[k+2]=-y;
        }
    }
    counts.sectors=cells;
    counts.instances=h.numInstances;
    return col::initIndex() && col::available();
}

namespace collision_source {
bool available() { return file!=nullptr; }
bool index(col::ModelIndex* out,int count) {
    static_assert(sizeof(col::ModelIndex)==sizeof(ds::WorldColIndex));
    if (count!=header.numModels || !readAt(header.colOffset,out,count*sizeof(*out))) return false;
    for (int i=0;i<count;i++) {
        const auto& r=out[i];
        if (r.offset && (r.size<sizeof(col::Model) || uint64_t(r.offset)+r.size>uint64_t(length))) return false;
    }
    for (unsigned j=0;j<unsigned(header.gridW)*header.gridH;j++) {
        auto& cell=grid[j];
        unsigned reach=0;
        for (unsigned i=0;i<cell.count;i++) {
            auto& in=instances[cell.first+i];
            if (!world::collisionEnabled(in) || !out[in.model].offset) continue;
            unsigned r=header.sectorSize*12+out[in.model].radius+unsigned(std::abs(in.pos[2]/256));
            if (r>reach) reach=r;
        }
        cell.pad=reach>65535 ? 65535 : reach;
    }
    return true;
}
bool model(const col::ModelIndex& r,col::Model* m) {
    if (!readAt(r.offset,m,r.size)) return false;
    return sizeof(*m)+sizeof(col::Sphere)*m->numSpheres+sizeof(col::Box)*m->numBoxes+
        sizeof(col::Node)*m->numNodes+sizeof(col::Face)*m->numFaces+6*m->numVerts<=r.size;
}
}

namespace world {
int numModels() { return header.numModels; }
const Stats& stats() { return counts; }
int sectorsAt(SectorView* out,int capacity,float x,float y) {
    int n=0,side=header.sectorSize;
    int cx=int(floorf((x-header.originX)/side)),cy=int(floorf((y-header.originY)/side));
    for (int j=cy-7;j<=cy+7;j++) for (int i=cx-7;i<=cx+7;i++) {
        if (unsigned(i)>=header.gridW || unsigned(j)>=header.gridH || n>=capacity) continue;
        auto& cell=grid[j*header.gridW+i];
        if (cell.pad) out[n++]={instances+cell.first,cell.count,
            {(header.originX+i*side+side/2)*16,(header.originY+j*side+side/2)*16,0},cell.pad};
    }
    return n;
}
bool collisionEnabled(const Instance& in) { return !in.ipl && visibleInArea(in.area,0); }
bool nearSectorsPending() { return false; }
bool sectorsPending() { return false; }
bool entityCollisionModel(uint16_t) { return false; }
bool releaseRam(uint32_t,bool,bool) { return false; }
uint8_t detailFilter() { return 0; }
bool detailVisible(int) { return true; }
bool uproot(const col::Near&,roadprops::Impact&,int,int,int) { return false; }
}
// The offline PSP scene contains only static placements.
namespace scm_host {
bool objectSolid(int) { return false; }
bool objectIgnoresVehicle(int,int) { return false; }
bool objectContact(int,int,float,int,int) { return false; }
}

bool streamTerrain(float x,float y,float z) {
    col::update(x,-z,y);
    return !col::nearPending();
}
float ground(float x,float y,float z) {
    col::Hit hit;
    return col::groundAt(x,-z,y+.42f,y-1.5f,hit) && hit.nz>.55f ? hit.z : y;
}
float cameraClearance(float x,float y,float z,const Camera& goal) {
    float a[]={x,-z,y},b[]={goal.x,-goal.z,goal.y};
    col::Hit hit;
    return col::castCamera(a,b,hit) ? fmaxf(.02f,hit.t-.065f) : 1;
}

// Keep the longest step smaller than a pedestrian radius even when a
// frame stalls. Resolve the remaining horizontal component along the wall.
bool moveTerrain(float& x,float& y,float& z,float dx,float dz,float yaw,bool car,float lift,WallContact* wall,bool bike) {
    float length=hypotf(dx,dz);
    if (length<.00001f) return false;
    int steps=int(ceilf(length/.22f));
    float sx=sinf(yaw),cz=cosf(yaw);
    float startX=x,startZ=z;
    for (int i=0;i<steps;i++) {
        float nx=x+dx/steps,nz=z+dz/steps;
        auto push=[&](float offset,float height,float radius) {
            float px=nx+offset*sx,py=-nz+offset*cz;
            if (col::pushSphere(px,py,y+height,radius)) {
                if (wall) {
                    float xPush=px-(nx+offset*sx),zPush=-py-(nz-offset*cz);
                    if (xPush*dx+zPush*dz<wall->x*dx+wall->z*dz) *wall={xPush,zPush};
                }
                nx=px-offset*sx;
                nz=-py+offset*cz;
            }
        };
        if (bike) {
            push(.67f,.55f+lift,.35f);
            push(0,1+lift,.41f);
            push(-.67f,.55f+lift,.35f);
        } else if (car) {
            push(1.65f,1.05f,.94f);
            push(0,1.05f,.98f);
            push(-1.65f,1.05f,.94f);
        } else {
            for (float h:col::PED_SPHERE_Z) push(0,h+lift,col::PED_RADIUS);
        }
        // Do not teleport through an obstacle or drive into unloaded space.
        if (hypotf(nx-x,nz-z)>.48f) break;
        col::Hit floor;
        if (!col::groundAt(nx,-nz,y+.38f,y-1.5f,floor) || floor.nz<.55f) break;
        x=nx; y=floor.z; z=nz;
    }
    return (x-startX)*dx+(z-startZ)*dz<.15f*length*length;
}
