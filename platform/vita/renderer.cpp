#include "runtime.h"
#ifdef __vita__
#include <vitaGL.h>
#else
#include <GL/gl.h>
#endif
#include <math.h>
#include <initializer_list>

namespace vita {
namespace {
void color(unsigned rgb) { glColor4ub(rgb >> 16, (rgb >> 8) & 255, rgb & 255, 255); }
void rect(float x, float y, float w, float h, unsigned rgb) {
    color(rgb);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
}

// A single batch of flat-shaded faces exercises depth and projection
// without requiring a filesystem, texture pack or model loader.
void slab(float x, float z, float w, float d, float y, unsigned rgb) {
    color(rgb);
    glVertex3f(x, y, z);
    glVertex3f(x + w, y, z);
    glVertex3f(x + w, y, z + d);
    glVertex3f(x, y, z + d);
}
void block(float x, float z, float w, float d, float height, unsigned rgb) {
    slab(x, z, w, d, height, 0xeac0a0);
    color(rgb);
    for (float side : {z, z + d}) {
        glVertex3f(x, 0, side);
        glVertex3f(x + w, 0, side);
        glVertex3f(x + w, height, side);
        glVertex3f(x, height, side);
    }
    color(0x493f60);
    for (float side : {x, x + w}) {
        glVertex3f(side, 0, z);
        glVertex3f(side, 0, z + d);
        glVertex3f(side, height, z + d);
        glVertex3f(side, height, z);
    }
}
void street() {
    glBegin(GL_QUADS);
    slab(-130, -160, 260, 240, 0, 0x977888);
    for (int i = 0; i < 27; i++) {
        const float x = i * 5 - 67;
        block(x, -112 + (i % 3) * 3, 5, 6, 4 + (i * 17) % 13, 0x77577a);
    }
    for (int i = 0; i < 5; i++) {
        const float z = 32 - i * 28;
        slab(-65, z, 130, 10, .01f, 0x31344b);
        for (int side : {-1, 1}) {
            float x = side > 0 ? 10.f : -22.f;
            const int h = 5 + (i * 7 + side + 2) % 9;
            block(x, z - 15, 12, 11, h, side > 0 ? 0xad6660 : 0xd38a72);
            block(x + side * 17, z - 15, 13, 12, 9 + (i * 3 + side) % 7, 0x865878);
            for (int floor = 1; floor < h - 1; floor += 3)
                for (int j = 0; j < 4; j++) {
                    const float x0 = side * 9.97f, z0 = z - 14 + 2.6f * j;
                    color((i + j * 3 + floor + side) % 5 == 0 ? 0xffcc87 : 0x302d4a);
                    glVertex3f(x0, floor, z0);
                    glVertex3f(x0, floor + 1.2f, z0);
                    glVertex3f(x0, floor + 1.2f, z0 + 1.6f);
                    glVertex3f(x0, floor, z0 + 1.6f);
                }
        }
    }
    slab(-5, -140, 10, 200, .025f, 0x292d43);
    for (int i = -32; i < 14; i++) {
        for (int side : {-1, 1}) {
            slab(side * .14f - .04f, i * 4, .08f, 2.7f, .04f, 0xffca72);
            slab(side * 4.65f, i * 4, .11f, 4, .045f, 0xffdfb5);
        }
    }
    for (int i = 0; i < 10; i++)
        for (int side : {-1, 1}) {
            float x = side * 6.3f, z = 19 - i * 14;
            block(x, z, .18f, .18f, 5.6f, 0x3e3450);
            slab(x - (side > 0 ? 1.9f : 0), z, 2.08f, .18f, 5.61f, 0xffdf9a);
        }
    glEnd();
}

void digit(unsigned value, int x, int y = 23) {
    constexpr unsigned mask[] = {63, 6, 91, 79, 102, 109, 125, 7, 127, 111};
    constexpr int bars[][4] = {{0, 0, 12, 2},  {10, 0, 2, 11}, {10, 10, 2, 11}, {0, 19, 12, 2},
                               {0, 10, 2, 11}, {0, 0, 2, 11},  {0, 9, 12, 2}};
    for (int i = 0; i < 7; i++)
        if (mask[value] & (1u << i))
            rect(x + bars[i][0], y + bars[i][1], bars[i][2], bars[i][3], 0x7cf8c4);
}
void screen() {
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrtho(0, Width, Height, 0, -1, 1);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
}
} // namespace

void render(const Camera &camera, unsigned fps) {
    glViewport(0, 0, Width, Height);
    glClearColor(.21f, .20f, .38f, 1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    screen();
    const float horizon = Height * .5f + 480 * tanf(camera.pitch);
    glBegin(GL_QUADS);
    color(hasWorld() ? 0x508aca : 0x363361);
    glVertex2f(0, horizon - 300);
    glVertex2f(Width, horizon - 300);
    const unsigned sky = hasWorld() ? 0xc5ddec : 0xffb183;
    color(sky);
    glVertex2f(Width, horizon);
    glVertex2f(0, horizon);
    if (horizon < Height)
        rect(0, horizon, Width, Height - horizon, sky);
    glEnd();
    glEnable(GL_DEPTH_TEST);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glFrustum(-.15, .15, -.085, .085, .15, hasWorld() ? 350 : 220);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glRotatef(-camera.pitch * 57.29578f, 1, 0, 0);
    glRotatef(camera.yaw * 57.29578f, 0, 1, 0);
    glTranslatef(-camera.x, -camera.y, -camera.z);
    if (hasWorld())
        drawWorld(camera);
    else {
        glBegin(GL_TRIANGLE_FAN);
        color(0xffedb8);
        glVertex3f(0, 27, -136);
        for (int i = 0; i <= 48; i++) {
            const float a = i * 6.2831853f / 48;
            glVertex3f(14 * cosf(a), 27 + 14 * sinf(a), -136);
        }
        glEnd();
        street();
    }
    overlay(camera.paused, fps);
}
void drawSettings(unsigned volume, unsigned range) {
    // 5x7 labels, independent of the original HUD font.
    constexpr unsigned char labels[][7] = {{31, 16, 16, 31, 1, 1, 31},  {31, 16, 16, 30, 16, 16, 16},
                                           {17, 17, 10, 4, 10, 17, 17}, {17, 17, 17, 17, 17, 10, 4},
                                           {31, 4, 4, 4, 4, 4, 31},     {31, 16, 16, 30, 16, 16, 31},
                                           {17, 17, 17, 21, 21, 21, 10}};
    screen();
    glBegin(GL_QUADS);
    rect(336, 326, 288, 86, 0x14182c);
    for (int row = 0; row < 2; row++) {
        int y = 340 + row * 36;
        for (int i = 0; i < 3 + row; i++)
            for (int j = 0; j < 7; j++)
                for (int k = 0; k < 5; k++)
                    if (labels[3 * row + i][j] & (16 >> k))
                        rect(351 + 19 * i + 3 * k, y + j * 3, 3, 3, 0xe1eff9);
        unsigned value = row ? range : volume * 100 / 64;
        rect(440, y + 7, 98, 7, 0x444b63);
        rect(440, y + 7, 98.f * (row ? (range - 120) / 120.f : volume / 64.f), 7, 0xffca72);
        if (value >= 100)
            digit(value / 100, 555, y);
        if (value >= 10)
            digit(value / 10 % 10, 572, y);
        digit(value % 10, 589, y);
    }
    glEnd();
}
void drawProgress(unsigned step, unsigned total) {
    screen();
    glBegin(GL_QUADS);
    rect(232, 490, 496, 16, 0x14182c);
    rect(236, 494, 488.f * step / total, 8, 0x7cf8c4);
    glEnd();
}
void overlay(bool paused, unsigned fps) {
    screen();
    glBegin(GL_QUADS);
    rect(16, 15, 65, 37, 0x14182c);
    digit(fps / 100 % 10, 26);
    digit(fps / 10 % 10, 43);
    digit(fps % 10, 60);
    if (paused) {
        rect(444, 236, 72, 72, 0x14182c);
        rect(463, 254, 11, 36, 0xffca72);
        rect(486, 254, 11, 36, 0xffca72);
    }
    glEnd();
}
} // namespace vita
