#include "render/sprite2d.h"

namespace sprite {

// 2D art goes through an identity projection; quads emit NDC directly
// (virtual 640x480 -> [-1,1]x[+1,-1]). Each quad is drawn slightly nearer so
// later primitives always win the depth test on the same layer.
static int s_z16;   // depth step in v16 units (per-quad decrement)
static u8 s_alpha;
static bool s_overlay;
static int s_bound; // last glBindTexture id; binds reconfigure VRAM banks (costly)

void beginFrame() {
	s_overlay = false;
	s_z16 = 0;
	s_alpha = 31;
	s_bound = -1;
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	glMatrixMode(GL_MODELVIEW);
	glLoadIdentity();
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE);
}

void beginOverlay() {
	beginFrame();
	s_overlay = true;
	// Keep all 64 commands plus the SCM fade behind native transition fades.
	s_z16 = 288; // also reserve the four crosshair strokes
}

void alpha(u8 a) { s_alpha = a > 31 ? 31 : a; }

void endFrame() {
	s_bound = -1;
	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	gluPerspective(60, 256.0f / 192.0f, 0.1f, 200.0f);
	glMatrixMode(GL_MODELVIEW);
	glPolyFmt(POLY_ALPHA(31) | POLY_CULL_BACK);
}

static inline u16 rgb(const RGBA& c) { return RGB15(c.r >> 3, c.g >> 3, c.b >> 3); }

// same-texture runs (font glyphs) would otherwise rebind VRAM banks per quad
static inline void bind(int id) {
	if (id != s_bound) { glBindTexture(GL_TEXTURE_2D, id); s_bound = id; }
}

// virtual coords -> v16 NDC without soft-float: x*8 granularity (1/8px)
static inline v16 nx(int x8) { return (v16)((x8 - 2560) * 8 / 5); }
static inline v16 ny(int y8) { return (v16)((1920 - y8) * 32 / 15); }

static void quad(const Rect& rt, float u1, float v1, float u2, float v2, u16 c) {
	s_z16 -= 4; // -z is forward here (~0.001 in f32 terms)
	const int id = s_overlay ? 1 + (s_z16 / 4) % 62 : 0;
	glPolyFmt(POLY_ALPHA(s_alpha) | POLY_CULL_NONE | POLY_ID(id));
	glColor(c);
	glBegin(GL_QUADS);
	glTexCoord2t16((t16)(u1 * 4096), (t16)(v1 * 4096)); glVertex3v16(nx((int)(rt.left * 8)), ny((int)(rt.bottom * 8)), (v16)s_z16);
	glTexCoord2t16((t16)(u2 * 4096), (t16)(v1 * 4096)); glVertex3v16(nx((int)(rt.right * 8)), ny((int)(rt.bottom * 8)), (v16)s_z16);
	glTexCoord2t16((t16)(u2 * 4096), (t16)(v2 * 4096)); glVertex3v16(nx((int)(rt.right * 8)), ny((int)(rt.top * 8)), (v16)s_z16);
	glTexCoord2t16((t16)(u1 * 4096), (t16)(v2 * 4096)); glVertex3v16(nx((int)(rt.left * 8)), ny((int)(rt.top * 8)), (v16)s_z16);
	glEnd();
}

void draw(const tex::Texture* t, const Rect& rt, RGBA color) {
	if (!t) return;
	bind(t->id);
	// v=0 is the first texel row in memory = the image top on DS
	if (s_overlay) quad(rt, 0, t->h / 256.f, t->w / 256.f, 0, rgb(color));
	else quad(rt, 0, 1, 1, 0, rgb(color));
}

void drawRotated(const tex::Texture* t,const Rect& r,RGBA colour,float degrees) {
	// Rotate signed corners about the centre in virtual pixels, before the
	// unequal X/Y scaling to NDC. Positive angles turn clockwise on screen.
	const int angle=int(degrees*(32768.f/360.f));
	const int s=sinLerp(angle), c=cosLerp(angle);
	const int x=int((r.left+r.right)*4), y=int((r.top+r.bottom)*4);
	const int w=int((r.right-r.left)*4), h=int((r.bottom-r.top)*4);
	const int wx=w*c/4096, wy=w*s/4096, hx=-h*s/4096, hy=h*c/4096;
	const int xs[]={x-wx+hx,x+wx+hx,x+wx-hx,x-wx-hx};
	const int ys[]={y-wy+hy,y+wy+hy,y+wy-hy,y-wy-hy};
	for (int i=0;i<4;++i)
		if (xs[i]<-17920 || xs[i]>=23040 || ys[i]<-13439 || ys[i]>17279) return;
	bind(t->id);
	s_z16-=4;
	glPolyFmt(POLY_ALPHA(s_alpha)|POLY_CULL_NONE|POLY_ID(1+(s_z16/4)%62));
	glColor(rgb(colour));
	glBegin(GL_QUADS);
	for (int i=0;i<4;++i) {
		glTexCoord2t16((i==1 || i==2) ? t->w*16 : 0,i<2 ? t->h*16 : 0);
		glVertex3v16(nx(xs[i]),ny(ys[i]),s_z16);
	}
	glEnd();
}

void drawUV(const tex::Texture* t, const Rect& rt, float u1, float v1, float u2, float v2, RGBA color) {
	if (!t) return;
	bind(t->id);
	quad(rt, u1, v1, u2, v2, rgb(color));
}

void rect(const Rect& rt, RGBA color) {
	bind(0);
	quad(rt, 0, 0, 0, 0, rgb(color));
}

}
