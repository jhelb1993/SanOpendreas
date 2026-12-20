#pragma once
#include_next <GL/gl.h>

// Switch Mesa exposes desktop GL through EGL. Load the compatibility
// entry points once after SDL creates the context.
#ifdef __cplusplus
extern "C" {
#endif
#define NX_GL_FUNCTIONS(X) \
    X(glAlphaFunc) \
    X(glBegin) \
    X(glBindTexture) \
    X(glBlendFunc) \
    X(glClear) \
    X(glClearColor) \
    X(glColor3ub) \
    X(glColor3ubv) \
    X(glColor4f) \
    X(glColor4ub) \
    X(glColorPointer) \
    X(glDeleteTextures) \
    X(glDepthMask) \
    X(glDisable) \
    X(glDisableClientState) \
    X(glDrawArrays) \
    X(glDrawElements) \
    X(glEnable) \
    X(glEnableClientState) \
    X(glEnd) \
    X(glFogf) \
    X(glFogfv) \
    X(glFogi) \
    X(glFrustum) \
    X(glGenTextures) \
    X(glGetError) \
    X(glGetFloatv) \
    X(glGetIntegerv) \
    X(glLoadIdentity) \
    X(glMatrixMode) \
    X(glMultMatrixd) \
    X(glMultMatrixf) \
    X(glOrtho) \
    X(glPixelStorei) \
    X(glPolygonOffset) \
    X(glPopAttrib) \
    X(glPopMatrix) \
    X(glPushAttrib) \
    X(glPushMatrix) \
    X(glReadPixels) \
    X(glRectf) \
    X(glRotatef) \
    X(glScalef) \
    X(glTexCoord2d) \
    X(glTexCoord2f) \
    X(glTexCoordPointer) \
    X(glTexImage2D) \
    X(glTexParameteri) \
    X(glTexSubImage2D) \
    X(glTranslatef) \
    X(glVertex2f) \
    X(glVertex3dv) \
    X(glVertex3f) \
    X(glVertex3fv) \
    X(glVertexPointer) \
    X(glViewport)
#define NX_DECLARE(name) extern __typeof__(&name) nx_##name;
NX_GL_FUNCTIONS(NX_DECLARE)
#undef NX_DECLARE
#ifdef __cplusplus
}
#endif
#define glAlphaFunc nx_glAlphaFunc
#define glBegin nx_glBegin
#define glBindTexture nx_glBindTexture
#define glBlendFunc nx_glBlendFunc
#define glClear nx_glClear
#define glClearColor nx_glClearColor
#define glColor3ub nx_glColor3ub
#define glColor3ubv nx_glColor3ubv
#define glColor4f nx_glColor4f
#define glColor4ub nx_glColor4ub
#define glColorPointer nx_glColorPointer
#define glDeleteTextures nx_glDeleteTextures
#define glDepthMask nx_glDepthMask
#define glDisable nx_glDisable
#define glDisableClientState nx_glDisableClientState
#define glDrawArrays nx_glDrawArrays
#define glDrawElements nx_glDrawElements
#define glEnable nx_glEnable
#define glEnableClientState nx_glEnableClientState
#define glEnd nx_glEnd
#define glFogf nx_glFogf
#define glFogfv nx_glFogfv
#define glFogi nx_glFogi
#define glFrustum nx_glFrustum
#define glGenTextures nx_glGenTextures
#define glGetError nx_glGetError
#define glGetFloatv nx_glGetFloatv
#define glGetIntegerv nx_glGetIntegerv
#define glLoadIdentity nx_glLoadIdentity
#define glMatrixMode nx_glMatrixMode
#define glMultMatrixd nx_glMultMatrixd
#define glMultMatrixf nx_glMultMatrixf
#define glOrtho nx_glOrtho
#define glPixelStorei nx_glPixelStorei
#define glPolygonOffset nx_glPolygonOffset
#define glPopAttrib nx_glPopAttrib
#define glPopMatrix nx_glPopMatrix
#define glPushAttrib nx_glPushAttrib
#define glPushMatrix nx_glPushMatrix
#define glReadPixels nx_glReadPixels
#define glRectf nx_glRectf
#define glRotatef nx_glRotatef
#define glScalef nx_glScalef
#define glTexCoord2d nx_glTexCoord2d
#define glTexCoord2f nx_glTexCoord2f
#define glTexCoordPointer nx_glTexCoordPointer
#define glTexImage2D nx_glTexImage2D
#define glTexParameteri nx_glTexParameteri
#define glTexSubImage2D nx_glTexSubImage2D
#define glTranslatef nx_glTranslatef
#define glVertex2f nx_glVertex2f
#define glVertex3dv nx_glVertex3dv
#define glVertex3f nx_glVertex3f
#define glVertex3fv nx_glVertex3fv
#define glVertexPointer nx_glVertexPointer
#define glViewport nx_glViewport
