#include "platform/pc/world_view.h"
#include "platform/pc/game_state_bridge.h"
#include "platform/pc/platform/files.h"
#include <SDL.h>
#include <GL/gl.h>
#include <assert.h>
#include <stdio.h>
#include <string.h>

static pc_world_view view;

static void check_texture_index(void) {
    unsigned char seen[PC_TEXTURE_CACHE] = {0};
    unsigned count = 0;
    for (unsigned b = 0; b < sizeof view.texture_head / sizeof *view.texture_head; ++b) {
        for (unsigned i = view.texture_head[b]; i; i = view.textures[i - 1].next) {
            assert(i <= view.texture_count && !seen[i - 1]);
            seen[i - 1] = 1;
            assert(view.textures[i - 1].loaded);
            ++count;
        }
    }
    assert(count == view.texture_count && count <= view.texture_limit);
}

static pc_environment sample(unsigned hour) {
    pc_environment env;
    view.clock.hour = hour;
    pc_environment_update(&view.clock, 0, view.x, view.y, view.z, PC_VIEW_RANGE, &env);
    assert(env.fog_start >= 0 && env.fog_start < env.fog_end && env.fog_end <= PC_VIEW_RANGE);
    return env;
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : "game";
    if (!pc_world_open(&view, root)) return 1;
    unsigned links = 0;
    for (size_t i = 0; i < view.world.instance_count; ++i) {
        const int32_t lod = view.world.instances[i].lod;
        if (lod < 0) continue;
        assert((size_t)lod < view.world.instance_count);
        ++links;
    }
    assert(links);
    pc_files_set_root(root);
    pc_environment_init(view.x, view.y);
    const pc_environment night = sample(0), noon = sample(12);
    assert(memcmp(night.top, noon.top, 3) && memcmp(night.light, noon.light, 3));
    if (SDL_Init(SDL_INIT_VIDEO)) return 2;
    SDL_Window *window = SDL_CreateWindow("World test", 0, 0, 480, 270, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : NULL;
    if (!context) { fprintf(stderr, "%s\n", SDL_GetError()); return 3; }
    for (int i = 0; i < 40; ++i) {
        pc_world_draw(&view, 480, 270);
        assert(glGetError() == GL_NO_ERROR);
        if (!view.mesh_reads) break;
    }
    unsigned meshes = 0, textures = 0;
    for (unsigned i = 0; i < PC_MODEL_CACHE; ++i) meshes += view.cache[i].loaded > 0;
    for (unsigned i = 0; i < PC_TEXTURE_CACHE; ++i) textures += view.textures[i].loaded > 0;
    printf("frames=%u meshes=%u textures=%u reads=%u\n",view.frame,meshes,textures,view.mesh_reads);
    assert(meshes && textures && !view.mesh_reads);
    check_texture_index();
    static unsigned char rgb[270][480][3];
    glReadPixels(0, 0, 480, 270, GL_RGB, GL_UNSIGNED_BYTE, rgb);
    assert(glGetError() == GL_NO_ERROR);
    assert(memcmp(rgb[260][240], rgb[50][240], 3));
    if (argc > 2) {
        FILE *out = fopen(argv[2], "wb");
        if (!out) return 4;
        fprintf(out, "P6\n480 270\n255\n");
        for (int y = 269; y >= 0; --y) fwrite(rgb[y], 1, sizeof rgb[y], out);
        fclose(out);
    }
    view.clock.hour = 23;
    view.clock.minute = 59;
    view.clock_fraction = .95f;
    pc_world_move(&view, 0, 0, 0, 0, 0, .1f);
    assert(!view.clock.hour && !view.clock.minute);
    pc_world_draw(&view, 480, 270);
    unsigned char sky[3];
    glReadPixels(240, 260, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, sky);
    assert(glGetError() == GL_NO_ERROR && memcmp(sky, rgb[260][240], 3));
    printf("LOD links=%u, day/night rendering and midnight rollover OK\n", links);
    for (int low = 1; low >= 0; --low) {
        pc_world_set_low_end(&view, low);
        check_texture_index();
        assert(!view.texture_count);
        // Force eviction and current-frame protection with the real scene.
        if (low) view.texture_limit = 16;
        assert(view.view_range == (low ? 200.f : PC_VIEW_RANGE));
        for (unsigned i = view.model_limit; i < PC_MODEL_CACHE; ++i) assert(!view.cache[i].loaded);
        for (unsigned i = view.texture_limit; i < PC_TEXTURE_CACHE; ++i) assert(!view.textures[i].loaded);
        for (int i = 0; i < 60; ++i) {
            pc_world_draw(&view, 480, 270);
            check_texture_index();
            assert(view.mesh_reads <= (low ? 8u : 16u));
            if (!view.mesh_reads) break;
        }
        assert(!view.mesh_reads && glGetError() == GL_NO_ERROR);
        if (low) assert(view.texture_count == view.texture_limit);
        // Cross several cell windows in one frame, then revisit the original
        // window. Neither jump may reuse the previous camera's candidates.
        const float x=view.x, y=view.y;
        view.x=-2010;
        view.y=260;
        pc_world_draw(&view,480,270);
        assert(view.mesh_reads && view.mesh_reads<=view.read_limit);
        view.x=x;
        view.y=y;
        pc_world_draw(&view,480,270);
        unsigned touched=0;
        for (unsigned i=0;i<view.model_limit;++i)
            touched+=view.cache[i].loaded>0 && view.cache[i].last_used==view.frame;
        assert(touched && glGetError()==GL_NO_ERROR);
        check_texture_index();
    }
    pc_world_close(&view);
    check_texture_index();
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
