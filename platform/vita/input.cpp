#include "runtime.h"
#include <math.h>
#ifdef __vita__
#include <psp2/ctrl.h>
#endif

namespace vita {
#ifdef __vita__
Controls readPad() {
    SceCtrlData pad{};
    if (sceCtrlPeekBufferPositive(0, &pad, 1) <= 0)
        return {};
    const auto b = pad.buttons;
    auto axis = [](int v) { return (v - 127.5f) / 127.5f; };
    Controls c{axis(pad.lx),
               -axis(pad.ly),
               axis(pad.rx),
               -axis(pad.ry),
               float(bool(b & SCE_CTRL_RTRIGGER) - bool(b & SCE_CTRL_LTRIGGER)),
               0};
    if (b & SCE_CTRL_START)
        c.held |= SA_INPUT_PAUSE;
    if (b & SCE_CTRL_SELECT)
        c.held |= SA_INPUT_SCREEN;
    if (b & SCE_CTRL_CROSS)
        c.held |= SA_INPUT_SECONDARY;
    if (b & SCE_CTRL_TRIANGLE)
        c.held |= SA_INPUT_INTERACT;
    if (b & SCE_CTRL_SQUARE)
        c.held |= SA_INPUT_JUMP;
    if (b & (SCE_CTRL_CIRCLE | SCE_CTRL_RTRIGGER))
        c.held |= SA_INPUT_PRIMARY;
    if (b & SCE_CTRL_LTRIGGER)
        c.held |= SA_INPUT_AIM;
    if (b & SCE_CTRL_LEFT)
        c.held |= SA_INPUT_HORN;
    if (b & SCE_CTRL_RIGHT)
        c.held |= SA_INPUT_WALK;
    if (b & SCE_CTRL_UP)
        c.held |= SA_INPUT_NOSE_DOWN;
    if (b & SCE_CTRL_DOWN)
        c.held |= SA_INPUT_NOSE_UP;
    if (c.strafe > .32f)
        c.held |= SA_INPUT_RIGHT;
    if (c.strafe < -.32f)
        c.held |= SA_INPUT_LEFT;
    if (c.forward > .32f)
        c.held |= SA_INPUT_UP;
    if (c.forward < -.32f)
        c.held |= SA_INPUT_DOWN;
    return c;
}
#endif

// Rescale outside a radial dead zone so diagonals cannot move faster.
static void filter(float &x, float &y) {
    const float r = hypotf(x, y);
    if (r <= .16f) {
        x = y = 0;
        return;
    }
    const float scale = (fminf(1, r) - .16f) / (.84f * r);
    x *= scale;
    y *= scale;
}

void Camera::update(Controls c, float dt) {
    const uint32_t pressed = c.held & ~previous;
    if (pressed & SA_INPUT_INTERACT)
        *this = spawn();
    previous = c.held;
    if (pressed & SA_INPUT_PAUSE)
        paused = !paused;
    if (paused)
        return;
    dt = fminf(.05f, fmaxf(0, dt));
    filter(c.strafe, c.forward);
    filter(c.turn, c.look);
    yaw = remainderf(yaw + c.turn * dt * 2.3f, 6.2831853f);
    pitch = fminf(1.4f, fmaxf(-1.4f, pitch + c.look * dt * 1.7f));
    const float step = dt * ((c.held & SA_INPUT_SECONDARY) ? 24.f : 8.f);
    const float s = sinf(yaw), co = cosf(yaw);
    if (hasWorld()) {
        x = fminf(3000, fmaxf(-3000, x + step * (co * c.strafe + s * c.forward)));
        z = fminf(3000, fmaxf(-3000, z + step * (s * c.strafe - co * c.forward)));
        y = fminf(900, fmaxf(-40, y + step * c.lift));
        return;
    }
    x = fminf(46, fmaxf(-46, x + step * (co * c.strafe + s * c.forward)));
    z = fminf(26, fmaxf(-85, z + step * (s * c.strafe - co * c.forward)));
    y = fminf(38, fmaxf(.5f, y + step * c.lift));
}
} // namespace vita
