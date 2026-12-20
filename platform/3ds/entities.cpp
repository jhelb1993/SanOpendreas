// Immediate-mode subset for the shared actors, vehicle parts and effects.
// Matrices stay on the CPU. Each primitive is submitted once to PICA.
#include "gpu.h"
#include "indexed.h"
#include <GL/gl.h>
#include <cmath>
#include <cstring>

namespace {
constexpr unsigned Capacity = 150000, Slots = 512;
pc_vertex *vertices;
C3D_Tex textures[Slots],alphaRamp;
bool taken[Slots];
struct State {
    bool texture, blend, add, offset;
    bool depth = true, test = true;
    unsigned color = 0xffffffff, id;
    C3D_Tex* worldTexture=nullptr;
} state, attributes[8];
unsigned attrDepth, depth, used, start;
C3D_Mtx model[32], projection, savedProjection;
bool projMode, active;
int uniform, primitive, error;
float u, v;
unsigned char channel(float f) { return (unsigned char)(fminf(1, fmaxf(0, f)) * 255); }
} // namespace
namespace ctr {
bool initEntities() {
    vertices = (pc_vertex *)linearAlloc(sizeof(pc_vertex) * Capacity);
    // PICA uses a constant colour. Interpolate alpha via the otherwise
    // unused UVs of untextured fans (lamp halos, tail pools and shadows).
    u16 ramp[8*16];
    for (int i=0;i<128;i++) ramp[i]=0xfff0|(i&15);
    if (vertices && upload(alphaRamp,16,8,reinterpret_cast<const u8*>(ramp)))
        C3D_TexSetWrap(&alphaRamp,GPU_CLAMP_TO_EDGE,GPU_CLAMP_TO_EDGE);
    return vertices;
}
void resetEntities(const C3D_Mtx &proj, const C3D_Mtx &view, int location) {
    used = depth = attrDepth = 0;
    projMode = false;
    projection = proj;
    model[0] = view;
    uniform = location;
    state = {};
}
void closeEntities() {
    if (vertices)
        linearFree(vertices);
    if (alphaRamp.data) C3D_TexDelete(&alphaRamp);
    for (auto &tex : textures)
        if (tex.data)
            C3D_TexDelete(&tex);
}
} // namespace ctr

void glBegin(int mode) {
    active = true;
    start = used;
    primitive = mode;
}
static bool fanGradient() {
    return primitive==GL_TRIANGLE_FAN && !state.texture && state.blend && alphaRamp.data;
}
void glVertex3f(float x, float y, float z) {
    if (used >= Capacity)
        return;
    if (primitive == GL_QUADS && (used - start) % 6 == 3) {
        if (used + 3 > Capacity)
            return;
        vertices[used] = vertices[used - 3];
        vertices[used + 1] = vertices[used - 1];
        used += 2;
    }
    if (fanGradient()) {
        float alpha=float(state.color>>24)/255.f;
        vertices[used++]={{x,y,z},{(.5f+15*alpha)/16,.5f}};
    } else vertices[used++] = {{x, y, z}, {u, v}};
}
void glTexCoord2d(float x, float y) {
    u = x;
    v = 1 - y;
}
void glColor4ub(unsigned char r, unsigned char g, unsigned char b, unsigned char a) {
    unsigned color = IVec_Pack(r, g, b, a);
    // The HUD batches outlines and text in one primitive. PICA uses one constant per draw.
    if (active && primitive == GL_QUADS && used > start && (used - start) % 6 == 0 &&
        color != state.color) {
        glEnd();
        glBegin(GL_QUADS);
    }
    state.color = color;
}
void glColor4f(float r, float g, float b, float a) {
    glColor4ub(channel(r), channel(g), channel(b), channel(a));
}
static bool bindGeometry(const pc_vertex *data) {
    auto buf = C3D_GetBufInfo();
    BufInfo_Init(buf);
    if (BufInfo_Add(buf, data, sizeof(pc_vertex), 2, 0x10) < 0)
        return false;
    C3D_Mtx m;
    Mtx_Multiply(&m, &projection, &model[depth]);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uniform, &m);
    return true;
}
static void bindMaterial(bool gradient=false) {
    auto env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvColor(env, gradient ? state.color|0xff000000u : state.color);
    auto* texture=state.worldTexture ? state.worldTexture : ctr::entityTexture(state.id);
    if (gradient || (state.texture && texture)) {
        C3D_TexBind(0, gradient ? &alphaRamp : texture);
        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_CONSTANT);
        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    } else
        C3D_TexEnvSrc(env, C3D_Both, GPU_CONSTANT);
    C3D_DepthTest(state.test, GPU_GEQUAL, state.test && state.depth ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    C3D_AlphaTest(true, GPU_GREATER, state.blend ? 0 : 90);
    auto dest = state.blend ? (state.add ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA) : GPU_ZERO;
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, state.blend ? GPU_SRC_ALPHA : GPU_ONE, dest, GPU_ONE,
                   GPU_ZERO);
}
void glEnd() {
    active = false;
    unsigned n = used - start;
    if (primitive == GL_TRIANGLES || primitive == GL_QUADS)
        n -= n % 3;
    if (n < 3 || C3D_GetCmdBufUsage() > .92f)
        return;
    if (!bindGeometry(vertices + start))
        return;
    bindMaterial(fanGradient());
    C3D_DrawArrays(primitive == GL_TRIANGLE_FAN ? GPU_TRIANGLE_FAN
                   : primitive == GL_QUAD_STRIP ? GPU_TRIANGLE_STRIP
                                                : GPU_TRIANGLES,
                   0, n);
}
void glRectf(float x, float y, float x1, float y1) {
    glBegin(GL_TRIANGLE_FAN);
    glVertex3f(x, y, 0);
    glVertex3f(x1, y, 0);
    glVertex3f(x1, y1, 0);
    glVertex3f(x, y1, 0);
    glEnd();
}
void glEnable(int cap) {
    if (cap == GL_DEPTH_TEST)
        state.test = true;
    if (cap == GL_TEXTURE_2D)
        state.texture = true;
    if (cap == GL_BLEND)
        state.blend = true;
    if (cap == GL_POLYGON_OFFSET_FILL)
        state.offset = true;
}
void glDisable(int cap) {
    if (cap == GL_DEPTH_TEST)
        state.test = false;
    if (cap == GL_TEXTURE_2D)
        state.texture = false;
    if (cap == GL_BLEND)
        state.blend = false;
    if (cap == GL_POLYGON_OFFSET_FILL)
        state.offset = false;
}
void glDepthMask(int on) { state.depth = on; }
void glBlendFunc(int, int dest) { state.add = dest == GL_ONE; }
void glPolygonOffset(float, float) {}
void glPushAttrib(int) {
    if (attrDepth < 8)
        attributes[attrDepth++] = state;
}
void glPopAttrib() {
    if (attrDepth)
        state = attributes[--attrDepth];
}
void glMatrixMode(int mode) { projMode = mode == GL_PROJECTION; }
void glOrtho(float l, float r, float b, float t, float n, float f) {
    Mtx_OrthoTilt(&projection, l, r, b, t, n, f, false);
}
void glPushMatrix() {
    if (projMode) {
        savedProjection = projection;
        return;
    }
    if (depth < 31) {
        model[depth + 1] = model[depth];
        depth++;
    }
}
void glPopMatrix() {
    if (projMode) {
        projection = savedProjection;
        return;
    }
    if (depth)
        depth--;
}
void glLoadIdentity() { Mtx_Identity(projMode ? &projection : model + depth); }
void glTranslatef(float x, float y, float z) { Mtx_Translate(model + depth, x, y, z, true); }
void glScalef(float x, float y, float z) { Mtx_Scale(model + depth, x, y, z); }
void glRotatef(float deg, float x, float y, float z) {
    Mtx_Rotate(model + depth, FVec3_New(x, y, z), deg * .01745329252f, true);
}
void glGetFloatv(int, float *out) {
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++)
            out[4 * j + i] = model[depth].r[i].c[3 - j];
}
void glMultMatrixd(const double *a) {
    C3D_Mtx b, c;
    for (int i = 0; i < 4; i++)
        b.r[i] = FVec4_New(a[i], a[i + 4], a[i + 8], a[i + 12]);
    Mtx_Multiply(&c, model + depth, &b);
    model[depth] = c;
}
void glGenTextures(int n, unsigned *out) {
    for (int j = 0; j < n; j++) {
        unsigned i = 1;
        while (i < Slots && taken[i])
            i++;
        if (i == Slots) {
            error = 1;
            out[j] = 0;
            continue;
        }
        taken[i] = true;
        out[j] = i;
    }
}
void glDeleteTextures(int n, const unsigned *ids) {
    for (int i = 0; i < n; i++)
        if (ids[i] && ids[i] < Slots) {
            auto &t = textures[ids[i]];
            if (t.data)
                C3D_TexDelete(&t);
            t = {};
            taken[ids[i]] = false;
        }
}
void glBindTexture(int, unsigned id) { state.id = id; state.worldTexture=nullptr; }
// Borrow the map cache entry for the current primitive only.
void ctr::bindWorldTexture(C3D_Tex* tex) { state.id=0; state.worldTexture=tex; }
void glTexParameteri(int, int, int) {} // All shared entity textures use linear filtering.
int glGetError() {
    int e = error;
    error = 0;
    return e;
}
void glTexImage2D(int, int level, int internal, int w, int h, int, int format, int, const void *data) {
    if (level)
        return;
    if (!state.id || state.id >= Slots || w <= 0 || h <= 0) {
        error = 1;
        return;
    }
    if (!data && format == GL_RGB) {
        // The PC radar atlas is 1536 square. PICA needs power-of-two sizes.
        auto &t = textures[state.id];
        if (!C3D_TexInit(&t, 1024, 1024, GPU_RGB565)) {
            error = 1;
            return;
        }
        C3D_TexSetFilter(&t, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&t, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        return;
    }
    if (!data) {
        error = 1;
        return;
    }
    const int limit = internal == GL_ALPHA || internal == GL_FRONTEND_RGBA ? 512 : 128;
    static u16 pixels[512 * 512];
    int width = 8, height = 8;
    while (width < w && width < limit)
        width *= 2;
    while (height < h && height < limit)
        height *= 2;
    for (int y = 0; y < height; y++)
        for (int x = 0; x < width; x++) {
            int i = (y * h / height) * w + x * w / width;
            auto p = (const u8 *)data;
            unsigned color;
            if (format == GL_LUMINANCE)
                color = (p[i] >> 4) * 0x1110 + 15;
            else {
                p += 4 * i;
                color = internal == GL_ALPHA ? 0xfff0
                                             : ((p[0] & 240) << 8) | ((p[1] & 240) << 4) | (p[2] & 240);
                color |= p[3] >> 4;
            }
            pixels[y * width + x] = color;
        }
    if (!ctr::upload(textures[state.id], width, height, (const u8 *)pixels))
        error = 1;
}
void glTexSubImage2D(int, int, int x0, int y0, int w, int h, int format, int, const void *data) {
    auto &tex = textures[state.id];
    if (!tex.data)
        return;
    auto out = (u16 *)tex.data;
    constexpr int pattern[] = {0, 1, 4, 5, 16, 17, 20, 21};
    if (format == GL_RGBA) {
        // Full video frames reuse the same PICA allocation. Only the radar
        // path below uses partial RGB565 uploads and a 1536-wide source.
        if (x0 || y0 || w<=0 || h<=0 || !data) return;
        for (int y=0;y<tex.height;++y) for (int x=0;x<tex.width;++x) {
            int tile=((y>>3)*(tex.width>>3)+(x>>3))*64;
            auto src=(const u8*)data+4*((y*h/tex.height)*w+x*w/tex.width);
            out[tile+pattern[x&7]+2*pattern[y&7]]=
                ((src[0]&240)<<8)|((src[1]&240)<<4)|(src[2]&240)|15;
        }
        C3D_TexFlush(&tex);
        return;
    }
    for (int y = (y0 * 2 + 2) / 3; y < ((y0 + h) * 2 + 2) / 3; y++)
        for (int x = (x0 * 2 + 2) / 3; x < ((x0 + w) * 2 + 2) / 3; x++) {
            int tile = ((y >> 3) * 128 + (x >> 3)) * 64;
            out[tile + pattern[x & 7] + 2 * pattern[y & 7]] =
                ((const u16 *)data)[(y * 3 / 2 - y0) * w + x * 3 / 2 - x0];
        }
    if (x0 + w == 1536 && y0 + h == 1536)
        C3D_TexFlush(&tex);
}

namespace ctr {
void IndexedMesh::release() {
    if (batches)
        linearFree(batches);
    *this = {};
}

void IndexedMesh::build(const dff_geometry &g, bool skinned) {
    if (!g.vertices || !g.triangles || !g.materials || !g.material_count || g.material_count > 256 ||
        !g.vertex_count || g.vertex_count > 65536 || !g.triangle_count || g.triangle_count > 65536)
        return;
    const unsigned vertexBytes = skinned ? 0 : g.vertex_count * sizeof(pc_vertex);
    const unsigned bytes =
        g.material_count * sizeof(Batch) + vertexBytes + g.triangle_count * 3 * sizeof(uint16_t);
    // Leave space for the radar, streamed textures and audio. Fall back to
    // the shared immediate renderer when the cache cannot be allocated.
    if (linearSpaceFree() < bytes + 4 * 1024 * 1024)
        return;
    batches = static_cast<Batch *>(linearAlloc(bytes));
    if (!batches)
        return;
    auto *base = reinterpret_cast<unsigned char *>(batches + g.material_count);
    indices = reinterpret_cast<uint16_t *>(base + vertexBytes);
    if (!skinned) {
        fixed = reinterpret_cast<pc_vertex *>(base);
        for (unsigned i = 0; i < g.vertex_count; ++i) {
            auto v = g.vertices + 3 * i;
            fixed[i] = {{float(v[0]), float(v[1]), float(v[2])},
                        {g.uvs ? float(g.uvs[2 * i]) : 0.f, g.uvs ? 1 - float(g.uvs[2 * i + 1]) : 0.f}};
        }
    }
    unsigned used = 0;
    for (unsigned m = 0; m < g.material_count; ++m) {
        Batch batch{m, used, 0, 1.f};
        for (unsigned t = 0; t < g.triangle_count; ++t) {
            auto tri = g.triangles + 4 * t;
            if (tri[3] != m || tri[0] >= g.vertex_count || tri[1] >= g.vertex_count ||
                tri[2] >= g.vertex_count)
                continue;
            for (int i = 0; i < 3; ++i)
                indices[used++] = tri[i];
        }
        batch.count = used - batch.first;
        if (!batch.count)
            continue;
        // Match the immediate backend's final constant color per material.
        if (!skinned && g.normals) {
            auto n = g.normals + 3 * indices[used - 1];
            batch.shade = .78f + .18f * n[2] - .1f * n[0] + .08f * n[1];
        }
        if (count && !skinned) {
            auto &last = batches[count - 1];
            const auto &a = g.materials[last.material], &b = g.materials[m];
            if (last.shade == batch.shade && !memcmp(a.rgba, b.rgba, 4) && !strcmp(a.texture, b.texture)) {
                last.count += batch.count;
                continue;
            }
        }
        batches[count++] = batch;
    }
    if (!count || used != g.triangle_count * 3)
        release();
}

bool beginIndexed(const pc_vertex *data) {
    return C3D_GetCmdBufUsage() <= .92f && bindGeometry(data);
}

void drawIndexed(const uint16_t *indices, unsigned count) {
    if (C3D_GetCmdBufUsage() > .92f)
        return;
    bindMaterial();
    C3D_DrawElements(GPU_TRIANGLES, count, C3D_UNSIGNED_SHORT, indices);
}

bool drawSkinned(const IndexedMesh &mesh, const dff_geometry &g, const float *positions, unsigned texture,
                 const unsigned *materials) {
    if (!mesh.count || g.vertex_count > Capacity - used)
        return false;
    auto *out = vertices + used;
    used += g.vertex_count;
    for (unsigned i = 0; i < g.vertex_count; ++i) {
        auto pos = positions + 3 * i;
        out[i] = {{pos[0], pos[1], pos[2]}, {float(g.uvs[2 * i]), 1 - float(g.uvs[2 * i + 1])}};
    }
    if (!beginIndexed(out))
        return true;
    // Actor parts are opaque. Submit consecutive same-texture batches together.
    auto tex = [&](unsigned i) {
        unsigned m = mesh.batches[i].material;
        return materials && materials[m] ? materials[m] : texture;
    };
    for (unsigned i = 0; i < mesh.count;) {
        unsigned id = tex(i), first = mesh.batches[i].first, n = mesh.batches[i++].count;
        while (i < mesh.count && tex(i) == id)
            n += mesh.batches[i++].count;
        glBindTexture(GL_TEXTURE_2D, id);
        drawIndexed(mesh.indices + first, n);
    }
    return true;
}
} // namespace ctr

C3D_Tex* ctr::entityTexture(unsigned id) {
    return id && id<Slots && taken[id] && textures[id].data ? &textures[id] : nullptr;
}
