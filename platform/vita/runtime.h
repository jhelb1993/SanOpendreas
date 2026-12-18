#pragma once
#include "engine/input_bits.h"

namespace vita {
constexpr int Width = 960, Height = 544;
struct Controls {
    float strafe, forward, turn, look, lift;
    uint32_t held;
};
struct Camera {
    float x = 0, y = 2.1f, z = 14, yaw = 0, pitch = 0;
    bool paused = false;
    uint32_t previous = 0;
    void update(Controls controls, float dt);
};
bool openWorld(const char *path);
bool hasWorld();
void closeWorld();
unsigned drawWorld(const Camera &camera, const unsigned char *light = nullptr, int hour = 12,
                   float radius = 240);
void play(Camera &camera, Controls controls, float dt, unsigned fps, bool yolo);
bool chatKeyboardActive();
void closeGame();
void overlay(bool paused, unsigned fps);
void drawSettings(unsigned volume, unsigned range);
void drawProgress(unsigned step, unsigned total);
inline Camera spawn() {
    Camera c;
    if (hasWorld()) {
        c.x = 2495;
        c.y = 15.2f;
        c.z = 1664;
        c.yaw = -.35f;
    }
    return c;
}
Controls readPad();
void render(const Camera &camera, unsigned fps);
} // namespace vita
