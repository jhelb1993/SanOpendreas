#pragma once
// Fixed-function subset emitted by the shared entity renderers.
using GLuint = unsigned;
using GLfloat = float;
using GLdouble = double;
enum {
    GL_FALSE,
    GL_TRUE,
    GL_BLEND,
    GL_CULL_FACE,
    GL_LINEAR,
    GL_MODELVIEW_MATRIX,
    GL_ONE,
    GL_ONE_MINUS_SRC_ALPHA,
    GL_POLYGON_OFFSET_FILL,
    GL_QUAD_STRIP,
    GL_RGBA,
    GL_SRC_ALPHA,
    GL_TEXTURE_2D,
    GL_TEXTURE_MAG_FILTER,
    GL_TEXTURE_MIN_FILTER,
    GL_TRIANGLES,
    GL_TRIANGLE_FAN,
    GL_UNSIGNED_BYTE,
    GL_NO_ERROR = 0,
    GL_CURRENT_BIT = 1,
    GL_ENABLE_BIT = 2,
    GL_POLYGON_BIT = 4,
    GL_COLOR_BUFFER_BIT = 8,
    GL_DEPTH_BUFFER_BIT = 16
};
void glBegin(int);
void glEnd();
void glVertex3f(float, float, float);
inline void glVertex3dv(const double *v) { glVertex3f(v[0], v[1], v[2]); }
inline void glVertex3fv(const float *v) { glVertex3f(v[0], v[1], v[2]); }
void glTexCoord2d(float, float);
inline void glTexCoord2dv(const double *uv) { glTexCoord2d(uv[0], uv[1]); }
void glColor4ub(unsigned char, unsigned char, unsigned char, unsigned char);
inline void glColor3ub(unsigned char r, unsigned char g, unsigned char b) { glColor4ub(r, g, b, 255); }
inline void glColor3ubv(const unsigned char *p) { glColor3ub(p[0], p[1], p[2]); }
void glColor4f(float, float, float, float);
void glRectf(float, float, float, float);
void glEnable(int);
void glDisable(int);
void glDepthMask(int);
void glBlendFunc(int, int);
void glPolygonOffset(float, float);
void glPushAttrib(int);
void glPopAttrib();
void glLoadIdentity();
void glMultMatrixd(const double *);
void glPushMatrix();
void glPopMatrix();
void glRotatef(float, float, float, float);
void glTranslatef(float, float, float);
void glScalef(float, float, float);
void glGetFloatv(int, float *);
void glGenTextures(int, unsigned *);
void glDeleteTextures(int, const unsigned *);
void glBindTexture(int, unsigned);
void glTexImage2D(int, int, int, int, int, int, int, int, const void *);
void glTexParameteri(int, int, int);
int glGetError();
using GLint = int;
enum {
    GL_QUADS = 100,
    GL_TEXTURE_BIT = 128,
    GL_TRANSFORM_BIT = 256,
    GL_MODELVIEW,
    GL_PROJECTION,
    GL_DEPTH_TEST,
    GL_FOG,
    GL_RGB,
    GL_UNSIGNED_SHORT_5_6_5,
    GL_ALPHA,
    GL_LUMINANCE,
    GL_UNPACK_ALIGNMENT,
    GL_TEXTURE_WRAP_S,
    GL_TEXTURE_WRAP_T,
    GL_CLAMP_TO_EDGE,
    GL_FRONTEND_RGBA,
    GL_LINEAR_MIPMAP_LINEAR
};
void glMatrixMode(int);
void glOrtho(float, float, float, float, float, float);
inline void glTexCoord2f(float x, float y) { glTexCoord2d(x, y); }
inline void glVertex2f(float x, float y) { glVertex3f(x, y, 0); }
void glTexSubImage2D(int, int, int, int, int, int, int, int, const void *);
inline void glGetIntegerv(int, int *v) { *v = 1; }
inline void glPixelStorei(int, int) {}
