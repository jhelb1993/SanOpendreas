#pragma once

// SA:MP fixed camera. tan(70 degrees / 2) at 4:3, preserving vertical
// framing on wide screens. Shared by world, sky and 3D text projection.
#define MP_FIXED_HALF_HEIGHT 0.525156f

static inline float pc_game_half_height(float zoom) {
#ifdef __3DS__
    return zoom>1.f ? .20027f : .600861f;
#else
    return .7f/zoom;
#endif
}

#include "platform/pc/multiplayer.h"

// Render-only angles in radians except roll (degrees, matching SCM).
// A zero halfHeight leaves the gameplay or weapon projection in charge.
typedef struct { float yaw,pitch,roll,halfHeight; } mp_lens;
#ifdef __cplusplus
extern "C"
#endif
int mp_render_view(pc_world_view *view,mp_camera *saved,mp_lens *lens);
