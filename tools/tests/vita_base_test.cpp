// Host smoke test for the Vita camera and the shared fixed-function draw path.
#include "platform/vita/runtime.h"
#include <SDL2/SDL.h>
#include <GL/gl.h>
#define PC_TEST_VITA_BATCH
#include "platform/pc/mesh_draw.h"
#include <cassert>
#include <cmath>
#include <cstdio>

static void checkMeshBatches() {
    using namespace vita;
    glViewport(0, 0, Width, Height);
    glClear(GL_COLOR_BUFFER_BIT);
    pc_mesh::Triangles batch(true, true);
    // Cross the old 8 MiB immediate pool limit, ending with one partial batch.
    for (unsigned i = 0; i <= 32768; ++i) {
        float x = i == 0 ? -.5f : i == 32768 ? .5f : 2.f;
        for (int j = -1; j <= 1; ++j) {
            const double uv[] = {.5 + j * .5, j == 0 ? 1. : 0.};
            batch.uv(uv);
            batch.color(i == 0, i != 0, 0, 1);
            batch.vertex(x + j * .2f, j == 0 ? .2f : -.2f, 0);
        }
    }
    batch.end();
    unsigned char left[4]{}, right[4]{};
    glReadPixels(Width / 4, Height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, left);
    glReadPixels(3 * Width / 4, Height / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, right);
    assert(left[0] == 255 && !left[1] && !right[0] && right[1] == 255);
    assert(!glIsEnabled(GL_VERTEX_ARRAY) && !glIsEnabled(GL_TEXTURE_COORD_ARRAY) &&
           !glIsEnabled(GL_COLOR_ARRAY) && glGetError() == GL_NO_ERROR);
    glColor4f(1, 1, 1, 1);
}

int main(int argc, char **argv) {
    using namespace vita;
    Camera camera;
    camera.update({.05f, -.05f, .05f, .05f, 0, 0}, 1);
    assert(camera.x == 0 && camera.z == 14 && camera.yaw == 0);
    camera.update({1, 1, 0, 0, 0, 0}, 1);
    assert(fabsf(hypotf(camera.x, camera.z - 14) - .4f) < .001f);
    Controls pause{0, 1, 0, 0, 0, SA_INPUT_PAUSE};
    float z = camera.z;
    camera.update(pause, .03f);
    camera.update(pause, .03f);
    assert(camera.paused && camera.z == z);
    camera.update({0, 0, 0, 0, 0, SA_INPUT_INTERACT}, .03f);
    assert(!camera.paused && camera.x == 0 && camera.z == 14);

    if (SDL_Init(SDL_INIT_VIDEO)) {
        puts(SDL_GetError());
        return 1;
    }
    SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
    auto *window =
        SDL_CreateWindow("Vita smoke", 0, 0, Width, Height, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    auto context = window ? SDL_GL_CreateContext(window) : nullptr;
    if (!context) {
        puts(SDL_GetError());
        return 1;
    }
    checkMeshBatches();
    render(camera, 60);
    static unsigned char pixels[Height][Width][3];
    glReadPixels(0, 0, Width, Height, GL_RGB, GL_UNSIGNED_BYTE, pixels);
    assert(glGetError() == GL_NO_ERROR);
    assert(pixels[Height - 80][Width / 2][2] > pixels[80][Width / 2][2]);
    // The two yellow lines must pass through the foreground at road height.
    for (int side = -1; side <= 1; side += 2) {
        int yellow = 0;
        for (int dx = 1; dx <= 20; dx++) {
            const auto *pixel = pixels[Height - 1 - 480][Width / 2 + side * dx];
            if (pixel[0] > 240 && pixel[1] > 185 && pixel[1] < 220 && pixel[2] < 140)
                ++yellow;
        }
        assert(yellow >= 6);
    }
    float depth = 1;
    glReadPixels(Width / 2, 80, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
    assert(depth > 0 && depth < 1);
    if (argc > 1) {
        auto *f = fopen(argv[1], "wb");
        assert(f);
        fprintf(f, "P6\n%d %d\n255\n", Width, Height);
        for (int i = Height - 1; i >= 0; i--)
            fwrite(pixels[i], 1, sizeof pixels[i], f);
        fclose(f);
    }
    camera.update(pause, .03f);
    render(camera, 60);
    unsigned char bar[3]{};
    glReadPixels(468, Height / 2, 1, 1, GL_RGB, GL_UNSIGNED_BYTE, bar);
    assert(bar[0] > 240 && bar[2] < 150 && glGetError() == GL_NO_ERROR);
    assert(!openWorld("/nonexistent/vita-world") && !hasWorld());
    if (argc > 1)
        assert(!openWorld(argv[1]) && !hasWorld());
    if (argc == 4) {
        assert(openWorld(argv[2]));
        camera = spawn();
        assert(camera.x == 2495 && camera.z == 1664);
        camera.update({0, 1, 0, 0, 0, 0}, .04f);
        assert(camera.z < 1664 && camera.z > 1663);
        camera.update({0, 0, 0, 0, 0, SA_INPUT_INTERACT}, .01f);
        assert(camera.z == 1664);
        Camera views[] = {camera, {-1980, 56, -260, 0, -.42f}, {2020, 18, -1150}, camera};
        for (unsigned k = 0; k < 4; k++) {
            for (int i = 0; i < 95; i++)
                render(views[k], 60);
            glReadPixels(0, 0, Width, Height, GL_RGB, GL_UNSIGNED_BYTE, pixels);
            assert(glGetError() == GL_NO_ERROR);
            unsigned hits = 0, lit = 0;
            for (int x = 20; x < Width; x += 40) {
                glReadPixels(x, 80, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &depth);
                if (depth > 0 && depth < 1) {
                    ++hits;
                    auto *rgb = pixels[80][x];
                    if (rgb[0] + rgb[1] + rgb[2] > 60)
                        ++lit;
                }
            }
            printf("View %u: %u foreground samples\n", k, hits);
            assert(hits > 8 && lit > 8);
            char path[1024];
            snprintf(path, sizeof path, "%s%u.ppm", argv[3], k);
            auto *f = fopen(path, "wb");
            assert(f);
            fprintf(f, "P6\n%d %d\n255\n", Width, Height);
            for (int i = Height - 1; i >= 0; i--)
                fwrite(pixels[i], 1, sizeof pixels[i], f);
            fclose(f);
        }
        // Cross several districts under cache pressure, then reopen with cold caches.
        for (int i = 0; i < 180; ++i) {
            Camera travel = camera;
            travel.x -= i * 7.f;
            travel.z += 80.f * sinf(i * .035f);
            render(travel, 60);
            assert(glGetError() == GL_NO_ERROR);
        }
        closeWorld();
        assert(!hasWorld());
        assert(openWorld(argv[2]));
        render(camera, 60);
        assert(glGetError() == GL_NO_ERROR);
        closeWorld();
    }
    SDL_GL_DeleteContext(context);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("Vita host checks passed (controls, depth, frame and pause overlay)");
}
