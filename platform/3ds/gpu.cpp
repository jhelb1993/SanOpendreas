#include "gpu.h"
#include "platform/pc/atmosphere.h"
#include "platform/pc/mp_projection.h"
#include "visibility.h"
#include <GL/gl.h>
extern "C" float pc_weapon_zoom(void);
extern "C" void pc_draw_signal(int, const float *);
#include <cstring>
extern "C" {
extern u8 _binary_shader_shbin_start[], _binary_shader_shbin_end[];
}
namespace ctr {
namespace {
DVLB_s *shader;
shaderProgram_s program;
C3D_RenderTarget *target;
C3D_Mtx cameraMatrix;
int mvp, fade;
float halfHeight,rollDeg;
} // namespace
bool init() {
    if (!C3D_Init(1024 * 1024))
        return false;
    target = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (!target)
        return false;
    C3D_RenderTargetSetOutput(target, GFX_TOP, GFX_LEFT,
                              GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                                  GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) |
                                  GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
    shader = DVLB_ParseFile(reinterpret_cast<u32 *>(_binary_shader_shbin_start),
                            _binary_shader_shbin_end - _binary_shader_shbin_start);
    if (!shader || R_FAILED(shaderProgramInit(&program)) ||
        R_FAILED(shaderProgramSetVsh(&program, &shader->DVLE[0])))
        return false;
    C3D_BindProgram(&program);
    mvp = shaderInstanceGetUniformLocation(program.vertexShader, "mvp");
    auto attr = C3D_GetAttrInfo();
    AttrInfo_Init(attr);
    AttrInfo_AddLoader(attr, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(attr, 1, GPU_FLOAT, 2);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthTest(true, GPU_GEQUAL, GPU_WRITE_ALL);
    C3D_AlphaTest(true, GPU_GREATER, 114);
    fade = shaderInstanceGetUniformLocation(program.vertexShader, "fade");
    return mvp >= 0 && fade >= 0;
}
void shutdown() {
    shaderProgramFree(&program);
    DVLB_Free(shader);
    C3D_Fini();
}
void begin(const vita::Camera &camera, const pc_environment *env, float scriptedHeight,float roll) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    u32 clear = 0x80b6dcff;
    if (env)
        clear =
            (u32(env->horizon[0]) << 24) | (u32(env->horizon[1]) << 16) | (u32(env->horizon[2]) << 8) | 255;
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, clear, 0);
    C3D_FrameDrawOn(target);
    C3D_Mtx projection, view;
    rollDeg=roll;
    halfHeight = scriptedHeight ? scriptedHeight : pc_game_half_height(pc_weapon_zoom());
    frustum.begin(camera,halfHeight,roll);
    Mtx_PerspTilt(&projection, 2.f*atanf(halfHeight), C3D_AspectRatioTop, .15f, 300.f, false);
    Mtx_Identity(&view);
    if (roll) Mtx_RotateZ(&view,roll*.01745329252f,true);
    Mtx_RotateX(&view, -camera.pitch, true);
    Mtx_RotateY(&view, camera.yaw, true);
    Mtx_Translate(&view, -camera.x, -camera.y, -camera.z, true);
    Mtx_Multiply(&cameraMatrix, &projection, &view);
    resetEntities(projection, view, mvp);
}
// PICA stage 1 interpolates RGB only. Stage 0 retains cutout and glass alpha.
// The vertex shader uses texture V for the sky and camera depth for the map.
void sky(const vita::Camera &camera, const pc_environment &env) {
    auto stage = C3D_GetTexEnv(1);
    C3D_TexEnvInit(stage);
    C3D_TexEnvColor(stage, IVec_Pack(env.horizon[0], env.horizon[1], env.horizon[2], 255));
    C3D_TexEnvSrc(stage, C3D_RGB, GPU_PREVIOUS, GPU_CONSTANT, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(stage, C3D_RGB, GPU_INTERPOLATE);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, fade, 0, 1, 0, 0);
    glPushAttrib(GL_ENABLE_BIT | GL_CURRENT_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_TEXTURE_2D);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glOrtho(-1, 1, -1, 1, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glColor3ubv(env.top);
    const float extent=rollDeg ? 2.f : 1.f;
    if (rollDeg) {
        glScalef(240.f/400,1,1);
        glRotatef(rollDeg,0,0,1);
    }
    float h = fmaxf(-extent-1, -tanf(camera.pitch) / halfHeight);
    glBegin(GL_QUADS);
    auto row = [extent](float y, float v) {
        glTexCoord2d(0, v);
        glVertex2f(-extent, y);
        glVertex2f(extent, y);
        glTexCoord2d(0, 0);
        glVertex2f(extent, y + 1);
        glVertex2f(-extent, y + 1);
    };
    row(h, 1);
    for (float y=h+1;y<extent;y+=1) row(y,0);
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
    C3D_TexEnvInit(stage);
    pc_sky_draw(camera.yaw, -camera.pitch, halfHeight, 400.f/240, 1,rollDeg);
    C3D_TexEnvColor(stage, IVec_Pack(env.horizon[0], env.horizon[1], env.horizon[2], 255));
    C3D_TexEnvSrc(stage, C3D_RGB, GPU_PREVIOUS, GPU_CONSTANT, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(stage, C3D_RGB, GPU_INTERPOLATE);
    const float scale = 1.f / fmaxf(1.f, env.fog_end - env.fog_start);
    C3D_FVUnifSet(GPU_VERTEX_SHADER, fade, -scale, 0, env.fog_end * scale, 0);
}
void endFog() { C3D_TexEnvInit(C3D_GetTexEnv(1)); }
bool upload(C3D_Tex &tex, unsigned w, unsigned h, const unsigned char *pixels) {
    if (w < 8 || h < 8 || (w & (w - 1)) || (h & (h - 1)) || !C3D_TexInit(&tex, w, h, GPU_RGBA4))
        return false;
    // The pack stores RGBA4444 in row order. PICA uses 8x8 Morton tiles.
    auto dst = static_cast<u16 *>(tex.data);
    constexpr unsigned interleave[] = {0, 1, 4, 5, 16, 17, 20, 21};
    for (unsigned y = 0; y < h; y++)
        for (unsigned x = 0; x < w; x++) {
            unsigned tile = ((y >> 3) * (w >> 3) + (x >> 3)) * 64;
            unsigned i = (y * w + x) * 2;
            dst[tile + interleave[x & 7] + 2 * interleave[y & 7]] = pixels[i] | (pixels[i + 1] << 8);
        }
    C3D_TexSetFilter(&tex, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&tex, GPU_REPEAT, GPU_REPEAT);
    C3D_TexFlush(&tex);
    return true;
}
void draw(const float *m, const unsigned char *p, unsigned size, C3D_Tex *(*texture)(unsigned),
          const unsigned char *light, const float *pose,const mp_placement* obj,int layer) {
    if (C3D_GetCmdBufUsage() > .94f)
        return;
    C3D_Mtx model, transform;
    for (int i = 0; i < 4; i++)
        model.r[i] = FVec4_New(m[i], m[i + 4], m[i + 8], m[i + 12]);
    if (pose) {
        C3D_Mtx motion, rotated;
        Mtx_Identity(&motion);
        Mtx_Translate(&motion, m[12] + pose[0], m[13] + pose[2] - pose[6], m[14] - pose[1], true);
        Mtx_Rotate(&motion, FVec3_New(pose[4], 0, pose[5]), C3D_AngleFromDegrees(pose[3]), true);
        Mtx_Translate(&motion, 0, pose[6], 0, true);
        for (int j = 0; j < 3; ++j)
            model.r[j].w = 0;
        Mtx_Multiply(&rotated, &motion, &model);
        model = rotated;
    }
    Mtx_Multiply(&transform, &cameraMatrix, &model);
    C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, mvp, &transform);
    C3D_Tex* lastTex=nullptr;
    u32 lastTint=0;
    bool configured=false;
    const auto end = p + size;
    while (p < end) {
        auto g = reinterpret_cast<const pc_geometry *>(p);
        auto v = reinterpret_cast<const pc_vertex *>(g + 1);
        auto buf = C3D_GetBufInfo();
        BufInfo_Init(buf);
        if (BufInfo_Add(buf, v, sizeof(pc_vertex), 2, 0x10) < 0)
            return;
        p = reinterpret_cast<const unsigned char *>(v + g->vertices);
        for (unsigned i = 0; i < g->batches; i++) {
            if (C3D_GetCmdBufUsage() > .94f)
                return;
            auto b = reinterpret_cast<const pc_batch *>(p);
            p += sizeof *b;
            if (layer>=0 && b->material!=layer) {
                p+=(b->count*2+3)&~3u;
                continue;
            }
            auto mat=obj && b->material<16 ? obj->materials[b->material] : nullptr;
            uint8_t rgba[4];
            auto color=mp_tint(mat,b->color,rgba);
            auto tex=mat ? entityTexture(mp_material_texture(mat)) : nullptr;
            if (!tex) tex=texture(mp_map_texture(mat,vw_texture(b)));
            auto channel = [&](int i) { return light ? color[i] * light[i] / 255 : color[i]; };
            u32 tint=IVec_Pack(channel(0), channel(1), channel(2), color[3]);
            if (!configured || tex!=lastTex || tint!=lastTint) {
                auto env = C3D_GetTexEnv(0);
                if (!configured || bool(tex)!=bool(lastTex)) {
                    C3D_TexEnvInit(env);
                    if (tex) {
                        C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_CONSTANT);
                        C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
                    } else C3D_TexEnvSrc(env, C3D_Both, GPU_CONSTANT);
                }
                C3D_TexEnvColor(env,tint);
                if (tex && tex!=lastTex) C3D_TexBind(0,tex);
                lastTex=tex;
                lastTint=tint;
                configured=true;
            }
            C3D_DrawElements(GPU_TRIANGLES, b->count, C3D_UNSIGNED_SHORT, p);
            p += (b->count * 2 + 3) & ~3u;
        }
    }
}
void signal(int id, const float *matrix) {
    double m[16];
    for (int i = 0; i < 16; i++)
        m[i] = matrix[i];
    glPushMatrix();
    glMultMatrixd(m);
    pc_draw_signal(id, matrix);
    glPopMatrix();
    C3D_AlphaTest(true, GPU_GREATER, 114);
}
} // namespace ctr
