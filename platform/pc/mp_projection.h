#pragma once

// SA:MP fixed camera. tan(70 degrees / 2) at 4:3, preserving vertical
// framing on wide screens. Shared by world, sky and 3D text projection.
#define MP_FIXED_HALF_HEIGHT 0.525156f

#ifdef __3DS__
static inline float mp_ctr_half_height(float zoom) {
    return zoom>1.f ? .20027f : .600861f;
}
#endif
