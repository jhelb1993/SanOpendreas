#include "platform/pc/script_stream.h"
#include "platform/pc/preview_assets.h"
#include "runtime.h"
#include "src/game/world_area.h"
#if defined(__vita__) || defined(__3DS__)
extern "C" int pc_current_area();
#else
static int pc_current_area() { return 0; }
#endif
#include "platform/pc/online_world.h"
#include "world_pack.h"
#ifndef __3DS__
#include "platform/pc/entity_view.h"
#endif
#ifdef __vita__
#include <vitaGL.h>
extern "C" {
#include "platform/pc/world_view.h"
int pc_prop_pose(const ipl_instance *, float *);
void pc_draw_signal(int, const float *);
}
#elif defined(__3DS__)
#include "platform/3ds/gpu.h"
#include "platform/3ds/pack.h"
#include "platform/pc/roadside.h"
#include "platform/3ds/visibility.h"
#else
#include <GL/gl.h>
#include <cassert>
#endif
#include <cstdio>
#include <cmath>
#include <zlib.h>

namespace vita {
#ifdef __vita__
const ipl_instance *instanceFor(unsigned index, int id);
#endif
namespace {
static_assert(sizeof(vw_record) == 16 && sizeof(vw_place) == 96 && sizeof(pc_vertex) == 20 &&
              sizeof(pc_batch) == 136);
constexpr unsigned Grid = 64, GraceFrames = 3;
#ifdef __3DS__
constexpr unsigned TextureSlots = 512, MeshBytes = 6 * 1024 * 1024;
constexpr unsigned TextureBudget = 6 * 1024 * 1024, TextureScale = 1;
using Handle = C3D_Tex *;
C3D_Tex gpuTextures[TextureSlots];
unsigned char *arena;
#else
using Handle = GLuint;
constexpr unsigned TextureSlots = 1024, MeshBytes = 16 * 1024 * 1024;
alignas(16) unsigned char arena[MeshBytes];
// Limit live RGBA8 texels separately from handles. Keep the last three
// submitted frames intact while the GPU finishes reading their textures.
constexpr unsigned TextureBudget = 40 * 1024 * 1024, TextureScale = 2;
#endif
unsigned textureBytes, retirements, firstFree;
FILE *file;
vw_header header;
vw_record records[VW_LIMIT];
vw_place places[VW_PLACES + 1];
vw_catalog catalog;
unsigned cells[Grid * Grid], next[VW_PLACES + 1];
unsigned frame, used, reads, uploads;
struct Mesh {
    // The arena fits in 24 bits. Round bounds outwards and leave
    // oversized models visible rather than truncating their radius.
    unsigned offset : 24;
    unsigned radius : 8;
    unsigned stamp;
};
static_assert(MeshBytes <= (1u << 24) && sizeof(Mesh)==8);
Mesh meshes[VW_LIMIT];
static_assert(VW_LIMIT <= 65536 && VW_PLACES <= 65536 && TextureSlots <= 65535);
uint16_t order[VW_LIMIT];
unsigned resident;
#ifdef __3DS__
CtrBounds spheres[VW_LIMIT];
#else
alignas(16) unsigned char compressed[65536], pixels[VW_SIDE * VW_SIDE * 4];
#endif
struct Texture {
    Handle gl;
    unsigned id, stamp;
};
Texture textures[TextureSlots];
uint16_t slot[VW_LIMIT];
struct Item {
    bool drawn, pending, covered;
};
Item items[VW_PLACES + 1];
// Zero-based offsets let the final placement (ID 65536) fit too.
uint16_t visible[VW_PLACES];
unsigned visibleCount;

int cell(float x) { return int(fminf(Grid - 1, fmaxf(0, floorf(x / 128) + Grid / 2))); }
bool unpack(unsigned id, void *dst) {
    const auto &r = records[id];
#ifdef __3DS__
    return !fseek(file, r.offset, SEEK_SET) && fread(dst, 1, r.size, file) == r.size;
#else
    if (fseek(file, r.offset, SEEK_SET)) return false;
    if (r.compressed <= sizeof compressed) {
        uLongf n = r.size;
        return fread(compressed, 1, r.compressed, file) == r.compressed &&
               uncompress(static_cast<Bytef *>(dst), &n, compressed, r.compressed) == Z_OK && n == r.size;
    }
    // Large meshes inflate directly into their final arena range. A trailer
    // can cross a read boundary after the last output byte.
    z_stream stream{};
    stream.next_out = static_cast<Bytef *>(dst);
    stream.avail_out = r.size;
    if (inflateInit(&stream) != Z_OK) return false;
    unsigned remaining = r.compressed;
    Bytef overflow;
    int status = Z_OK;
    while (status == Z_OK && stream.total_out <= r.size) {
        if (!stream.avail_in) {
            if (!remaining) break;
            unsigned chunk = remaining > sizeof compressed ? sizeof compressed : remaining;
            if (fread(compressed, 1, chunk, file) != chunk) break;
            remaining -= chunk;
            stream.next_in = compressed;
            stream.avail_in = chunk;
        }
        if (!stream.avail_out) {
            stream.next_out = &overflow;
            stream.avail_out = 1;
        }
        status = inflate(&stream, Z_NO_FLUSH);
    }
    bool ok = status == Z_STREAM_END && stream.total_out == r.size;
    inflateEnd(&stream);
    return ok;
#endif
}
// Validate every range once before passing pointers to the GPU.
bool valid(const unsigned char *data, unsigned size, Mesh *mesh=nullptr) {
#ifndef __3DS__
    float max2=0;
#else
    (void)mesh;
#endif
    unsigned pos = 0;
    while (pos < size) {
        if (size - pos < sizeof(pc_geometry))
            return false;
        auto g = reinterpret_cast<const pc_geometry *>(data + pos);
        pos += sizeof *g;
        if (!g->vertices || g->vertices > (size - pos) / sizeof(pc_vertex))
            return false;
#ifndef __3DS__
        if (mesh) {
            auto vertices=reinterpret_cast<const pc_vertex *>(data+pos);
            for (unsigned i=0;i<g->vertices;++i) {
                const float *v=vertices[i].xyz;
                float d=v[0]*v[0]+v[1]*v[1]+v[2]*v[2];
                if (d>max2) max2=d;
            }
        }
#endif
        pos += sizeof(pc_vertex) * g->vertices;
        for (unsigned i = 0; i < g->batches; i++) {
            if (size - pos < sizeof(pc_batch))
                return false;
            auto b = reinterpret_cast<const pc_batch *>(data + pos);
            pos += sizeof *b;
            unsigned t = vw_texture(b);
            if (t > header.records || (t && !records[t].width) || !b->count || b->count % 3 ||
                b->count > (size - pos) / 2)
                return false;
            auto indices = reinterpret_cast<const uint16_t *>(data + pos);
            for (unsigned j = 0; j < b->count; j++)
                if (indices[j] >= g->vertices)
                    return false;
            pos += (b->count * 2 + 3) & ~3u;
        }
    }
#ifndef __3DS__
    if (mesh) mesh->radius=unsigned(fminf(255,ceilf(sqrtf(max2))+1));
#endif
    return pos == size;
}
// Compact only between frames. Placements hold IDs, never arena pointers.
void compact() {
    unsigned keep = 0;
    used = 0;
    for (unsigned i = 0; i < resident; i++) {
        unsigned id = order[i];
        auto &m = meshes[id];
        if (m.stamp != frame - 1) {
            m = {};
            continue;
        }
        memmove(arena + used, arena + m.offset, records[id].size);
        m.offset = used;
        used += records[id].size;
        order[keep++] = id;
    }
    resident = keep;
}
bool acquire(unsigned id) {
    auto &m = meshes[id];
    auto &r = records[id];
    if (!m.stamp) {
        if (!reads || !r.size || r.size > MeshBytes - used)
            return false;
        --reads;
        if (!unpack(id, arena + used) || !valid(arena + used, r.size, &m)) {
            r.size = 0;
            return false;
        }
        order[resident++] = id;
        m.offset = used;
        used += r.size;
    }
    m.stamp = frame;
    return true;
}
void release(Handle handle) {
#ifdef __3DS__
    C3D_TexDelete(handle);
#else
    glDeleteTextures(1, &handle);
#endif
}
// A texture remains mapped and reusable during the grace period. If the
// working set is too recent, defer the miss instead of stalling the GPU.
Texture *reserveTexture(unsigned bytes) {
    // Advance lazily so failed uploads leave the slot available for retry.
    if (bytes <= TextureBudget - textureBytes) {
        while (firstFree < TextureSlots && textures[firstFree].gl) ++firstFree;
        if (firstFree < TextureSlots) return &textures[firstFree];
    }
    for (;;) {
        Texture *oldest = nullptr;
        for (auto &t : textures) {
            if (t.gl && frame - t.stamp > GraceFrames &&
                (!oldest || frame - t.stamp > frame - oldest->stamp)) {
                oldest = &t;
            }
        }
        if (!oldest || !retirements) {
            uploads = 0;
            return nullptr;
        }
#if !defined(__vita__) && !defined(__3DS__)
        assert(frame - oldest->stamp > GraceFrames && slot[oldest->id] == unsigned(oldest - textures) + 1);
#endif
        --retirements;
        slot[oldest->id] = 0;
        textureBytes -= TextureScale * records[oldest->id].size;
        release(oldest->gl);
        *oldest = {};
        unsigned index = unsigned(oldest - textures);
        if (index < firstFree) firstFree = index;
        if (bytes <= TextureBudget - textureBytes)
            return oldest;
    }
}
Handle texture(unsigned id) {
    if (!id)
        return 0;
    auto &r = records[id];
    if (!slot[id]) {
        if (!uploads || !r.size)
            return 0;
        const unsigned bytes = TextureScale * r.size;
        auto *entry = reserveTexture(bytes);
        if (!entry)
            return 0;
        --uploads;
#ifndef __3DS__
        if (!unpack(id, pixels)) {
            r.size = 0;
            return 0;
        }
#endif
        auto &t = *entry;
#ifdef __3DS__
        auto &tex = gpuTextures[entry - textures];
        if (!C3D_TexInit(&tex, r.width, r.height, GPU_RGBA4))
            return nullptr;
        if (!unpack(id, tex.data)) {
            C3D_TexDelete(&tex);
            r.size = 0;
            return nullptr;
        }
        C3D_TexSetFilter(&tex, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&tex, GPU_REPEAT, GPU_REPEAT);
        C3D_TexFlush(&tex);
        t.gl = &tex;
#else
        glGenTextures(1, &t.gl);
        if (!t.gl)
            return 0;
        glBindTexture(GL_TEXTURE_2D, t.gl);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        // Unpack backwards in the same staging buffer for RGBA8-only devices.
        for (unsigned i = r.size / 2; i--;) {
            unsigned v = pixels[i * 2] | (unsigned(pixels[i * 2 + 1]) << 8);
            for (unsigned k = 0; k < 4; k++)
                pixels[i * 4 + k] = ((v >> (12 - k * 4)) & 15) * 17;
        }
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, r.width, r.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
#endif
        t.id = id;
        textureBytes += bytes;
        slot[id] = unsigned(entry - textures) + 1;
    }
    auto &t = textures[slot[id] - 1];
    t.stamp = frame;
    return t.gl;
}
#ifndef __3DS__
GLuint lastMapTexture;
bool knownMapTexture;
pc_visibility::View mapCamera;
#endif
bool draw(const vw_place &place, const unsigned char *light,const mp_placement* obj=nullptr) {
    const auto *p = arena + meshes[place.mesh].offset;
    int layer=-1;
#if defined(__vita__) || defined(__3DS__)
    if (!obj && pc_tag_model(place.model))
        layer=pc_tag_layer(place.matrix[12],-place.matrix[14],place.matrix[13]);
#endif
#ifdef __3DS__
    const float* m=place.matrix;
    float pose[7];
    bool fallen=roadside::debrisCount && roadside::pose(place.model,m[12],-m[14],m[13],pose);
    ctr::draw(m, p, records[place.mesh].size, texture,light,fallen ? pose : nullptr,obj,layer);
    if (!fallen && place.model>=1283 && place.model<=1352)
        ctr::signal(place.model,m);
#else
    const auto *end = p + records[place.mesh].size;
    bool fallen=false;
#ifdef __vita__
    float pose[7];
    const auto *in = instanceFor(place.instance, place.model);
    fallen = in && pc_prop_pose(in, pose);
#endif
    const auto radius=meshes[place.mesh].radius;
    if (!obj && !fallen && radius<255 && (place.model<1283 || place.model>1352) &&
        mapCamera.distanceSquared(place.matrix[12],-place.matrix[14],place.matrix[13],radius)<0) return false;
    glPushMatrix();
#ifdef __vita__
    if (fallen) {
        float rotation[16];
        memcpy(rotation, place.matrix, sizeof rotation);
        glTranslatef(rotation[12] + pose[0], rotation[13] + pose[2] - pose[6], rotation[14] - pose[1]);
        glRotatef(pose[3], pose[4], 0, pose[5]);
        glTranslatef(0, pose[6], 0);
        rotation[12] = rotation[13] = rotation[14] = 0;
        glMultMatrixf(rotation);
    } else
#endif
        glMultMatrixf(place.matrix);
    while (p < end) {
        auto g = reinterpret_cast<const pc_geometry *>(p);
        auto v = reinterpret_cast<const pc_vertex *>(g + 1);
        glVertexPointer(3, GL_FLOAT, sizeof *v, v->xyz);
        glTexCoordPointer(2, GL_FLOAT, sizeof *v, v->uv);
        p = reinterpret_cast<const unsigned char *>(v + g->vertices);
        for (unsigned i = 0; i < g->batches; i++) {
            auto b = reinterpret_cast<const pc_batch *>(p);
            p += sizeof *b;
            if (layer>=0 && b->material!=layer) {
                p+=(b->count*2+3)&~3u;
                continue;
            }
            auto mat=obj && b->material<16 ? obj->materials[b->material] : nullptr;
            uint8_t rgba[4];
            auto color=mp_tint(mat,b->color,rgba);
#ifdef __vita__
            GLuint tex=mp_material_texture(mat);
            if (!tex) tex=texture(mp_map_texture(mat,vw_texture(b)));
#else
            GLuint tex = texture(vw_texture(b));
#endif
            // Uploaded textures bind themselves. Dynamic material draws
            // can also change GL state, so only reuse ordinary map binds.
            if (obj || !knownMapTexture || tex!=lastMapTexture) {
                if (tex) {
                    glEnable(GL_TEXTURE_2D);
                    glBindTexture(GL_TEXTURE_2D, tex);
                } else glDisable(GL_TEXTURE_2D);
                lastMapTexture=tex;
                knownMapTexture=!obj;
            }
            if (light)
                glColor4ub(color[0] * light[0] / 255, color[1] * light[1] / 255,
                           color[2] * light[2] / 255, mat && mat->color ? color[3] : 255);
            else
                glColor4ub(color[0], color[1], color[2], mat && mat->color ? color[3] : 255);
            glDrawElements(GL_TRIANGLES, b->count, GL_UNSIGNED_SHORT, p);
            p += (b->count * 2 + 3) & ~3u;
        }
    }
#ifdef __vita__
    if (in && !fallen && place.model >= 1283 && place.model <= 1352) {
        pc_draw_signal(place.model, place.matrix);
        knownMapTexture=false;
    }
#endif
    glPopMatrix();
#endif
    return true;
}
bool load() {
#ifdef __3DS__
    constexpr unsigned magic = CTR_WORLD_MAGIC, extra = sizeof(CtrBounds);
#else
    constexpr unsigned magic = VW_MAGIC, extra = 0;
#endif
    auto &h = header;
    if (fread(&h, sizeof h, 1, file) != 1 || h.magic != magic || !h.records || h.records >= VW_LIMIT ||
        !h.places || h.places > VW_PLACES || h.directory < sizeof h)
        return false;
    unsigned a = h.records * sizeof(vw_record), b = h.places * sizeof(vw_place);
    if (fseek(file, 0, SEEK_END) || uint64_t(ftell(file)) != uint64_t(h.directory) + a + b + extra * h.records + sizeof catalog ||
        fseek(file, h.directory, SEEK_SET) || fread(records + 1, 1, a, file) != a ||
        fread(places + 1, 1, b, file) != b)
        return false;
    auto crc = crc32(crc32(0, (Bytef *)(records + 1), a), (Bytef *)(places + 1), b);
#ifdef __3DS__
    if (fread(spheres + 1, extra, h.records, file) != h.records)
        return false;
    crc = crc32(crc, (Bytef *)(spheres + 1), extra * h.records);
#endif
    if (fread(&catalog,1,sizeof catalog,file)!=sizeof catalog) return false;
    for (auto id:catalog.mesh) if (id>h.records || records[id].width) return false;
    crc=crc32(crc,(Bytef*)&catalog,sizeof catalog);
    if (crc != h.checksum)
        return false;
    for (unsigned i = 1; i <= h.records; i++) {
        auto &r = records[i];
        if (r.offset < sizeof h || uint64_t(r.offset) + r.compressed > h.directory || !r.compressed ||
#ifdef __3DS__
            r.compressed != r.size ||
#else
            r.compressed > VW_MAX + 65536u ||
#endif
            !r.size || r.size > VW_MAX)
            return false;
        if (r.width || r.height) {
#ifdef __3DS__
            if (!ctrDimension(r.width) || !ctrDimension(r.height))
                return false;
#endif
            if (!r.width || !r.height || r.width > VW_SIDE || r.height > VW_SIDE ||
                r.size != 2u * r.width * r.height)
                return false;
        } else if (r.size % 4)
            return false;
    }

    for (unsigned i = 1; i <= h.places; i++) {
        auto &p = places[i];
        if (!p.mesh || p.mesh > h.records || records[p.mesh].width || p.parent > h.places || p.parent == i)
            return false;
        for (float v : p.matrix)
            if (!std::isfinite(v))
                return false;

        const float *m = p.parent ? places[p.parent].matrix : p.matrix;
        unsigned key = cell(m[12]) + Grid * cell(m[14]);
        next[i] = cells[key];
        cells[key] = i;
    }
    return true;
}
} // namespace
bool openWorld(const char *path) {
    closeWorld();
    file = fopen(path, "rb");
    if (file && load()) {
#ifdef __3DS__
        arena = static_cast<unsigned char *>(linearAlloc(MeshBytes));
        if (!arena) {
            closeWorld();
            return false;
        }
#endif
        return true;
    }
    closeWorld();
    return false;
}
void closeWorld() {
    if (!file)
        return;
#ifdef __3DS__
    if (arena)
        linearFree(arena);
    arena = nullptr;
#endif
    fclose(file);
    file = nullptr;
    for (auto &t : textures) {
        if (t.gl)
            release(t.gl);
        t = {};
    }
    memset(cells, 0, sizeof cells);
    memset(slot, 0, sizeof slot);
    memset(meshes, 0, sizeof meshes);
    memset(items, 0, sizeof items);
    used = resident = visibleCount = frame = firstFree = textureBytes = 0;
}
#ifdef __3DS__
const vw_place *worldPlaces(unsigned &count) {
    count=file ? header.places : 0;
    return places+1;
}
#endif
bool hasWorld() { return file != nullptr; }
unsigned drawWorld(const Camera &c, const unsigned char *light, int hour, float radius) {
    ++frame;
    const int area=pc_current_area();
#ifdef __3DS__
    // Reject whole models before SD reads. IPL matrices are rigid transforms.
    auto outside = [&](const vw_place &p) {
        const auto &b = spheres[p.mesh];
        const float *m = p.matrix;
        float x = m[0]*b.x + m[4]*b.y + m[8]*b.z + m[12] - c.x;
        float y = m[1]*b.x + m[5]*b.y + m[9]*b.z + m[13] - c.y;
        float z = m[2]*b.x + m[6]*b.y + m[10]*b.z + m[14] - c.z;
        return ctr::frustum.outside(x, y, z, b.radius + 1);
    };
    reads = 12;
    uploads = 16;
#else
    knownMapTexture=false;
    if (light) mapCamera=pc_visibility::camera;
    else mapCamera.begin(c.x,-c.z,c.y,c.yaw,-c.pitch,.085f/.15f,
                         float(Width)/Height,350.f,false);
    reads = 6;
    uploads = 8;
#endif
    retirements = 12; // Bound work when several small images must make room for one large image.
    for (unsigned k = 0; k < visibleCount; ++k)
        items[visible[k] + 1].drawn = false;
    visibleCount = 0;
    if (MeshBytes - used < VW_MAX)
        compact();
#if defined(__vita__) || defined(__3DS__)
    float sx,sy;
    if (pc_scene_scan(&sx,&sy)) {
        for (int z=cell(-sy-80);z<=cell(-sy+80);z++)
            for (int x=cell(sx-80);x<=cell(sx+80);x++)
                for (unsigned i=cells[x+Grid*z];i;i=next[i]) {
                    const auto& p=places[i];
                    if (p.mesh) pc_scene_offer(p.model,p.area,p.matrix[12],-p.matrix[14],p.matrix[13]);
                }
    }
    int ids[PC_SCRIPT_MODELS+PC_SCENE_MODELS];
    unsigned requested=pc_script_models(ids);
    requested+=pc_scene_models(ids+requested);
    for (unsigned i=0;i<requested;++i) {
        unsigned id=ids[i];
        if (id>=300 && (id<400 || id>611) && id<VW_MODELS && catalog.mesh[id])
            acquire(catalog.mesh[id]);
    }
    if (!pc_ambient_streaming()) reads=0;
    int count,first;
    auto* plan=mp_render_plan(c.x,c.y,c.z,radius,&count,&first);
    unsigned reserve=reads/4;
    reads-=reserve;
    for (int i=first;i>=0;i=plan[i].next) {
        unsigned model=mp_custom_fallback(plan[i].place);
        if (model>=VW_MODELS || !catalog.mesh[model]) model=plan[i].place->model;
        if (model<VW_MODELS && catalog.mesh[model]) acquire(catalog.mesh[model]);
    }
    reads+=reserve;
#endif
    // Resolve near detail first, then distant detail and finally LOD parents.
    for (int pass = 0; pass < 3; pass++) {
        // Placements are binned by the LOD anchor. The first pass can
        // only accept anchors inside 110 m. Keep the exact test below.
        const float reach = (pass == 0 ? fminf(radius,110.f) : radius) + .01f;
        const int left=cell(c.x-reach), right=cell(c.x+reach);
        const int bottom=cell(c.z-reach), top=cell(c.z+reach);
        for (int z = bottom; z <= top; z++)
            for (int x = left; x <= right; x++) {
                // Edge cells also hold placements beyond the grid limits.
                if (x>0 && z>0 && x<int(Grid)-1 && z<int(Grid)-1) {
                    const float dx=fmaxf(0,fabsf(c.x-((x-int(Grid)/2)*128+64))-64);
                    const float dz=fmaxf(0,fabsf(c.z-((z-int(Grid)/2)*128+64))-64);
                    if (dx*dx+dz*dz>reach*reach) continue;
                }
                for (unsigned i = cells[x + Grid * z]; i; i = next[i]) {
                    auto &p = places[i];
                    if (!world::visibleInArea(p.area,area)) continue;
                    if (p.on != p.off &&
                        (p.on < p.off ? hour < p.on || hour >= p.off : hour < p.on && hour >= p.off))
                        continue;
                    if ((p.range > 0) != (pass == 2))
                        continue;
                    const auto &anchor = p.parent ? places[p.parent] : p;
                    float dx = anchor.matrix[12] - c.x, dz = anchor.matrix[14] - c.z,
                          d2 = dx * dx + dz * dz;
                    if (d2 > radius * radius || (pass < 2 && (d2 >= 110 * 110) != pass) ||
                        (p.parent && d2 > anchor.range * anchor.range))
                        continue;
#if defined(__vita__) || defined(__3DS__)
                    if (mp_removed(p.model,p.matrix[12],-p.matrix[14],p.matrix[13])) {
                        if (p.parent) items[p.parent].covered=true;
                        continue;
                    }
#endif
                    auto &state = items[i];
                    if (pass == 2 && state.covered && !state.pending) {
                        state.covered = false;
                        continue;
                    }
                    state.pending = state.covered = false;
#ifdef __3DS__
                    if (outside(p)) {
                        if (p.parent)
                            items[p.parent].covered = true;
                        continue;
                    }
#endif
                    bool ok = acquire(p.mesh);
                    if (p.parent) {
                        if (ok)
                            items[p.parent].covered = true;
                        else
                            items[p.parent].pending = true;
                    }
                    if (ok) {
                        visible[visibleCount++] = i - 1;
                        state.drawn = true;
                    }
                }
            }
    }
#ifndef __3DS__
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glEnable(GL_ALPHA_TEST);
    glAlphaFunc(GL_GREATER, .45f);
#endif
    unsigned drawn = 0;
#if defined(__vita__) || defined(__3DS__)
    for (int i=0;i<count;i++) {
        const auto& item=*plan[i].place;
        vw_place p{};
        p.instance=~0u;
        if (item.custom) {
            bool handled=mp_draw_custom(&item,light,nullptr);
#ifdef __vita__
            // Dynamic material batches leave their client arrays disabled.
            glEnableClientState(GL_VERTEX_ARRAY);
            glEnableClientState(GL_TEXTURE_COORD_ARRAY);
#endif
            if (handled) { ++drawn; continue; }
        }
        p.model=mp_custom_fallback(&item);
        if (unsigned(p.model)>=VW_MODELS || !catalog.mesh[p.model]) p.model=item.model;
        if (unsigned(p.model)>=VW_MODELS || !catalog.mesh[p.model]) continue;
        p.mesh=catalog.mesh[p.model];
        if (meshes[p.mesh].stamp!=frame) continue;
        memcpy(p.matrix,item.matrix,sizeof p.matrix);
        if (draw(p,light,&item)) ++drawn;
    }
#endif
    for (unsigned k = 0; k < visibleCount; k++) {
        auto &p = places[visible[k] + 1];
        if (p.parent && items[p.parent].drawn)
            continue;
        if (draw(p,light)) ++drawn;
    }
#ifndef __3DS__
    glDisable(GL_ALPHA_TEST);
    glDisable(GL_TEXTURE_2D);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    glDisableClientState(GL_VERTEX_ARRAY);
#endif
#if !defined(__vita__) && !defined(__3DS__)
    // Host regression check for stale handles and drift in byte accounting.
    for (unsigned i = 0; i < firstFree; ++i) assert(textures[i].gl);
    unsigned liveBytes = 0;
    for (const auto &t : textures) {
        if (!t.gl)
            continue;
        assert(t.id && slot[t.id] == unsigned(&t - textures) + 1);
        liveBytes += 4u * records[t.id].width * records[t.id].height;
    }
    assert(liveBytes == textureBytes && liveBytes <= TextureBudget);
#endif
    return drawn;
}
} // namespace vita


#if defined(__vita__) || defined(__3DS__)
int mp_bind_stock_material(void*,const mp_material* mat) {
    auto tex=vita::texture(mp_map_texture(mat,0));
    if (!tex) return 0;
#ifdef __3DS__
    ctr::bindWorldTexture(tex);
#else
    glBindTexture(GL_TEXTURE_2D,tex);
#endif
    return 1;
}
static unsigned packedMaterial(uint64_t key) {
    using namespace vita;
    struct Entry { uint64_t key; unsigned id; };
    static Entry cache[256];
    auto& entry=cache[key%256];
    if (entry.key!=key) {
        entry={key,0};
        for (unsigned i=1;i<=header.records;i++) if (records[i].width && catalog.key[i]==key) {
            entry.id=i;
            break;
        }
    }
    return entry.id;
}
unsigned mp_map_texture(const mp_material* mat,unsigned fallback) {
    if (!mat || mat->kind!=1 || !*mat->texture || mat->model>=32768) return fallback;
    using namespace vita;
    unsigned id=*mat->txd ? packedMaterial(pc_key(PC_TEXTURE,mat->txd,mat->texture)) : 0;
    if (!id && mat->model<VW_MODELS && catalog.key[0]==VW_TXD_PREFIXES) {
        const unsigned mesh=catalog.mesh[mat->model];
        if (mesh) id=packedMaterial(pc_key_part(catalog.key[mesh],mat->texture));
    }
    return id ? id : fallback;
}
#endif

#if defined(__vita__) || defined(__3DS__)
int pc_packed_mesh_state(int id) {
    using namespace vita;
    unsigned key=unsigned(id)<VW_MODELS ? catalog.mesh[id] : 0;
    if (!file || !key || key>header.records || !records[key].size) return -1;
    return meshes[key].stamp ? 1 : 0;
}
unsigned preview::packedMesh(unsigned id,uint8_t* output,unsigned capacity) {
    using namespace vita;
    unsigned key=id<VW_MODELS ? catalog.mesh[id] : 0;
    if (!file || !key || key>header.records) return 0;
    unsigned size=records[key].size;
    if (!size || size>capacity) return 0;
    if (!output) return size;
    return unpack(key,output) && valid(output,size) ? size : 0;
}

bool preview::packedTexture(unsigned key,uint8_t* output,uint16_t& w,uint16_t& h) {
    using namespace vita;
    if (!file || !key || key>header.records) return false;
    const auto& r=records[key];
    if (!r.width || !r.height || r.width>VW_SIDE || r.height>VW_SIDE ||
        r.size!=2u*r.width*r.height) return false;
    w=r.width; h=r.height;
    auto raw=output+r.size;
    if (!unpack(key,raw)) return false;
#ifdef __3DS__
    // Undo tools/portable/ctr_world.cpp::tile before sampling CPU-side.
    if (w%8 || h%8) return false;
    memcpy(output,raw,r.size);
    constexpr unsigned spread[]={0,1,4,5,16,17,20,21};
    for (unsigned y=0;y<h;y++) for (unsigned x=0;x<w;x++) {
        unsigned i=((y/8)*(w/8)+x/8)*64+spread[x%8]+2*spread[y%8];
        memcpy(raw+2*(y*w+x),output+2*i,2);
    }
#endif
    for (unsigned i=0;i<r.size/2;i++) {
        unsigned v=raw[2*i]|(unsigned(raw[2*i+1])<<8);
        for (unsigned k=0;k<4;k++) output[4*i+k]=((v>>(12-4*k))&15)*17;
    }
    return true;
}
#endif
