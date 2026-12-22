#include "platform/pc/script_world.h"
#include "platform/pc/placement_query.h"
#include "platform/pc/online_world.h"
#include "platform/nds/assets/ds_formats.h"
#include "game/collision.h"
#include "pack.h"
#include "platform/pc/roadside.h"
#include "game/collision_types.h"
#include "game/player.h"
#include "game/world.h"
#include "game/waterlevel.h"
#include "game/vehicledata.h"
#include "mem/mem.h"
#include "platform/collision_source.h"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace {
FILE *file;
ds::WorldHeader header;

ds::WorldSector *grid;
world::Instance *instances;
world::Stats stats;
long fileSize;
struct Prop {
    int id, limit;
};
Prop *props;
// Resolve online IDE IDs at load time, including non-breakable buildings.
uint16_t collisionSlots[20000];
unsigned modelCursor, placeCursor;
const ds::WorldSector *sectorAt(const int32_t *pos) {
    int x = int(floorf((pos[0] / 4096.f - header.originX) / header.sectorSize));
    int y = int(floorf((pos[1] / 4096.f - header.originY) / header.sectorSize));
    return unsigned(x) < header.gridW && unsigned(y) < header.gridH ? grid + y * header.gridW + x : nullptr;
}
bool readAt(FILE *source, unsigned offset, void *dst, size_t bytes) {
    return !fseek(source, offset, SEEK_SET) && fread(dst, 1, bytes, source) == bytes;
}
} // namespace
namespace player {
State g{};
}
namespace ctr {
bool openCollision() {
    file = fopen("sdmc:/3ds/sanopendreas/world.dwld", "rb");
    if (!file || fseek(file, 0, SEEK_END))
        return false;
    fileSize = ftell(file);
    if (fileSize <= 0 || !readAt(file, 0, &header, sizeof header) ||
        header.magic != DS_FOURCC('D', 'W', 'L', 'D') || (header.version != 6 && header.version != 7) ||
        header.sectorSize != 50 || !header.numModels || header.gridW > 256 || header.gridH > 256 ||
        header.numInstances > 100000)
        return false;
    static_assert(sizeof(world::Instance) == sizeof(ds::WorldInstance));
    unsigned count = header.gridW * header.gridH;
    props = (Prop *)mem::zalloc(header.numModels * sizeof(Prop), mem::TAG_WORLD);
    grid = (ds::WorldSector *)mem::alloc(count * sizeof(*grid), mem::TAG_WORLD);
    instances = (world::Instance *)mem::alloc(header.numInstances * sizeof(*instances), mem::TAG_WORLD);
    if (!props || !grid || !instances || !readAt(file, header.sectorsOffset, grid, count * sizeof(*grid)) ||
        !readAt(file, header.instancesOffset, instances, header.numInstances * sizeof(*instances)))
        return false;
    for (unsigned i = 0; i < count; i++)
        if (grid[i].first > header.numInstances || grid[i].count > header.numInstances - grid[i].first)
            return false;
    for (unsigned i = 0; i < header.numInstances; i++) {
        if (instances[i].model >= header.numModels)
            return false;
        // DWLD stores SA axes. world::Instance uses GL axes, as in makeGrid on PC.
        auto m = instances[i].m;
        for (int k = 0; k < 9; k += 3) {
            auto y = m[k + 1];
            m[k + 1] = m[k + 2];
            m[k + 2] = -y;
        }
    }
    stats.sectors = count;
    stats.instances = header.numInstances;
    return col::initIndex() && col::available();
}
// The DWLD grid uses model slots, the renderer uses original IDE ids.
// Resolve them once in small loading steps, never during an impact.
int linkCollision() {
    if (modelCursor < header.numModels) {
        ds::WorldModel models[128];
        unsigned n = header.numModels - modelCursor;
        if (n > 128)
            n = 128;
        if (!readAt(file, header.modelsOffset + modelCursor * sizeof(*models), models, n * sizeof(*models)))
            return -1;
        for (unsigned i = 0; i < n; ++i) {
            models[i].name[23] = 0;
            props[modelCursor++].limit = roadprops::limit(models[i].name);
        }
        return 0;
    }
    unsigned count;
    const auto *places = vita::worldPlaces(count);
    for (int k = 0; k < 512 && placeCursor < count; ++k) {
        const auto &p = places[placeCursor++];
        const auto *m = p.matrix;
        int32_t pos[] = {int32_t(lroundf(m[12] * 4096)), int32_t(lroundf(-m[14] * 4096)),
                         int32_t(lroundf(m[13] * 4096))};
        auto *cell = sectorAt(pos);
        if (!cell)
            continue;
        for (unsigned i = 0; i < cell->count; ++i) {
            const auto &in = instances[cell->first + i];
            auto &prop = props[in.model];
            if (prop.id || in.area!=p.area || in.ipl || memcmp(pos, in.pos, sizeof pos))
                continue;
            if (roadside::crate(p.model))
                prop.limit = 100;
            if (p.model>0 && p.model<20000) {
                prop.id=p.model;
                collisionSlots[p.model]=in.model+1;
                break;
            }
        }
    }
    return placeCursor == count ? 1 : 0;
}
void closeCollision() {
    col::shutdown();

    if (file)
        fclose(file);
    mem::free(grid);
    mem::free(instances);
    mem::free(props);
    props = nullptr;
    memset(collisionSlots,0,sizeof collisionSlots);
    grid = nullptr;
    instances = nullptr;
    file = nullptr;
    modelCursor = placeCursor = roadside::debrisCount = 0;
    stats = {};
    header = {};
}
} // namespace ctr
namespace collision_source {
bool available() { return file != nullptr; }
bool index(col::ModelIndex *out, int count) {
    static_assert(sizeof(col::ModelIndex) == sizeof(ds::WorldColIndex));
    if (count != header.numModels || !readAt(file, header.colOffset, out, sizeof(*out) * count))
        return false;
    for (int i = 0; i < count; i++) {
        const auto &r = out[i];
        if (r.offset && (r.size < sizeof(col::Model) || r.offset > unsigned(fileSize) ||
                         r.size > unsigned(fileSize) - r.offset))
            return false;
    }
    // Match the PC grid's conservative sector reach, including altitude.
    for (unsigned j = 0; j < unsigned(header.gridW) * header.gridH; ++j) {
        auto &cell = grid[j];
        unsigned reach = 0;
        for (unsigned i = 0; i < cell.count; ++i) {
            const auto &in = instances[cell.first + i];
            if (in.ipl || !out[in.model].offset)
                continue;
            unsigned r = header.sectorSize * 12 + out[in.model].radius + unsigned(abs(in.pos[2] / 256));
            if (r > reach)
                reach = r;
        }
        cell.pad = reach > 65535 ? 65535 : reach;
    }
    return true;
}
bool model(const col::ModelIndex &r, col::Model *m) {
    if (!readAt(file, r.offset, m, r.size))
        return false;
    return sizeof(*m) + sizeof(col::Sphere) * m->numSpheres + sizeof(col::Box) * m->numBoxes +
               sizeof(col::Node) * m->numNodes + sizeof(col::Face) * m->numFaces + 6 * m->numVerts <=
           r.size;
}
} // namespace collision_source
int pc_scm::placementState(int model,float x,float y,float z,float best,bool smashedOnly,int state) {
    if (!grid || !instances || !props || model<=0 || model>=20000 || !collisionSlots[model]) return state;
    roadside::Query query{x,y,z,best,smashedOnly,state};
    const float radius=sqrtf(best);
    for (int row=0;row<header.gridH;row++) {
        float by=header.originY+row*header.sectorSize;
        if (by>y+radius || by+header.sectorSize<y-radius) continue;
        for (int col=0;col<header.gridW;col++) {
            float bx=header.originX+col*header.sectorSize;
            if (bx>x+radius || bx+header.sectorSize<x-radius) continue;
            const auto& cell=grid[row*header.gridW+col];
            for (unsigned i=0;i<cell.count;i++) {
                const auto& in=instances[cell.first+i];
                if (props[in.model].id==model && query.visit(in)) return query.state;
            }
        }
    }
    return query.state;
}
namespace world {
int numModels() { return header.numModels; }
const Stats &stats() { return ::stats; }
int sectors(SectorView* out,int capacity) {
    return sectorsAt(out,capacity,player::g.x,player::g.y);
}
int sectorsAt(SectorView* out,int capacity,float focusX,float focusY) {
    int n = mp_game::objectSector(out,capacity);
    if (n<capacity) n+=pc_scm::objectSectors(out+n,capacity-n);
    const int side = header.sectorSize;
    const int cx = int(floorf((focusX - header.originX) / side));
    const int cy = int(floorf((focusY - header.originY) / side));
    for (int y = cy - 7; y <= cy + 7; y++)
        for (int x = cx - 7; x <= cx + 7; x++) {
            if (unsigned(x) >= header.gridW || unsigned(y) >= header.gridH || n >= capacity)
                continue;
            const auto &cell = grid[y * header.gridW + x];
            if (cell.count && cell.pad)
                out[n++] = {instances + cell.first,
                            cell.count,
                            {(header.originX + x * side + side / 2) * 16,
                             (header.originY + y * side + side / 2) * 16, 0},
                            cell.pad};
        }
    return n;
}

bool sectorsPending() { return false; }
bool nearSectorsPending() { return false; }
bool entityCollisionModel(uint16_t) { return false; }
bool releaseRam(uint32_t, bool, bool) { return false; }
uint8_t detailFilter() { return 0; }
bool detailVisible(int) { return true; }
bool collisionEnabled(const Instance &in) { return in.ipl==65535 || (visibleInArea(in.area,area()) && !in.ipl &&
        !mp_removed(props[in.model].id,in.pos[0]/4096.f,in.pos[1]/4096.f,in.pos[2]/4096.f)); }
bool uproot(const col::Near &n, roadprops::Impact &hit, int dx, int dy, int dz) {
    if (!props || n.model >= header.numModels)
        return false;
    auto &prop = props[n.model];
    if (!prop.id || !prop.limit || !roadside::breaks(hit, prop.limit, dx, dy, dz))
        return false;
    auto *cell = sectorAt(n.pos);
    if (!cell)
        return false;
    for (unsigned i = 0; i < cell->count; ++i) {
        auto &in = instances[cell->first + i];
        if (in.model == n.model && !in.ipl && !memcmp(in.pos, n.pos, sizeof n.pos))
            return roadside::retire(in, prop.id, prop.limit, n, hit, dx, dy);
    }
    return false;
}
} // namespace world
namespace pc_car {
void stepProps() { roadside::step(player::g.x, player::g.y); }
} // namespace pc_car

int mp_game::collisionModel(int id) {
    return unsigned(id)<20000 ? int(collisionSlots[id])-1 : -1;
}
