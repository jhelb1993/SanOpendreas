#pragma once
#include <vitaGL.h>
static inline void glTexCoord2d(double u, double v) { glTexCoord2f((float)u, (float)v); }
static inline void glTexCoord2dv(const double *uv) { glTexCoord2d(uv[0], uv[1]); }
// vitaGL saves enables and matrices, but has no current/texture attribute groups.
// Each shared draw pass sets its own colour and binds its own textures.
#ifndef GL_CURRENT_BIT
#define GL_CURRENT_BIT 0
#endif
#ifndef GL_TEXTURE_BIT
#define GL_TEXTURE_BIT 0
#endif
