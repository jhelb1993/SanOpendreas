#include "runtime.h"
#include "platform/pc/frontend.h"
#include <psp2/ctrl.h>
#include <psp2/kernel/processmgr.h>
#include <vitaGL.h>

// Keep the application heap separate from vitaGL's render pools.
extern "C" {
unsigned int _newlib_heap_size_user = 144 * 1024 * 1024;
}

int main() {
    using namespace vita;
    sceCtrlSetSamplingMode(SCE_CTRL_MODE_ANALOG_WIDE);
    vglInitExtended(8 * 1024 * 1024, Width, Height, 16 * 1024 * 1024, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_TRUE);
    pc_front_open("ux0:data/sanopendreas/game");
    int choice=FRONT_WAIT;
    uint32_t previous=0;
    uint64_t stamp=sceKernelGetProcessTimeWide();
    while (choice==FRONT_WAIT) {
        auto held=readPad().held;
        auto down=held & ~previous;
        previous=held;
        if ((held & (SA_INPUT_PAUSE|SA_INPUT_SCREEN))==(SA_INPUT_PAUSE|SA_INPUT_SCREEN)) {
            choice=FRONT_QUIT;
            break;
        }
        unsigned buttons=0;
        if (down & (SA_INPUT_UP|SA_INPUT_NOSE_DOWN)) buttons|=FRONT_UP;
        if (down & (SA_INPUT_DOWN|SA_INPUT_NOSE_UP)) buttons|=FRONT_DOWN;
        if (down & (SA_INPUT_SECONDARY|SA_INPUT_PAUSE)) buttons|=FRONT_OK;
        if (down & SA_INPUT_PRIMARY) buttons|=FRONT_BACK;
        if (down & (SA_INPUT_LEFT|SA_INPUT_HORN)) buttons|=FRONT_LEFT;
        if (down & (SA_INPUT_RIGHT|SA_INPUT_WALK)) buttons|=FRONT_RIGHT;
        if (down & SA_INPUT_JUMP) buttons|=FRONT_DELETE;
        uint64_t now=sceKernelGetProcessTimeWide();
        choice=pc_front_frame(buttons,(now-stamp)*.000001f,Width,Height);
        stamp=now;
        if (choice==FRONT_WAIT) vglSwapBuffers(GL_FALSE);
    }
    glFinish();
    pc_front_close();
    if (choice==FRONT_QUIT) return 0;
    openWorld("ux0:data/sanopendreas/world.vw");
    Camera camera = spawn();
    uint64_t last = sceKernelGetProcessTimeWide(), sample = last;
    unsigned frames = 0, fps = 0;
    for (;;) {
        const auto controls = readPad();
        if ((controls.held & (SA_INPUT_PAUSE | SA_INPUT_SCREEN)) == (SA_INPUT_PAUSE | SA_INPUT_SCREEN))
            break;
        const uint64_t now = sceKernelGetProcessTimeWide();
        const float dt = (now - last) * .000001f;
        last = now;
        if (now - sample >= 1000000) {
            fps = unsigned((frames * 1000000ULL + (now - sample) / 2) / (now - sample));
            frames = 0;
            sample = now;
        }
        play(camera, controls, dt, fps, choice==FRONT_YOLO);
        vglSwapBuffers(chatKeyboardActive() ? GL_TRUE : GL_FALSE);
        ++frames;
    }
    glFinish();
    closeGame();
    closeWorld();
    return 0;
}
