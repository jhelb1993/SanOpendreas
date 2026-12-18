#include "platform/video.h"
#include "mem/mem.h"
#include "platform/fs.h"
#include <errno.h>
#include <sys/stat.h>
#ifdef SANOPENDREAS_ASMTEST
#include "platform/timing.h"
#endif

#include <nds.h>
#include <stdio.h>
#include <string.h>

namespace video {

static constexpr u16 DEFAULT_CLEAR = RGB15(10, 14, 22);

static Fog s_fog;
static bool s_fogOn;
static u16 s_clear = DEFAULT_CLEAR;
static bool s_manualSort;
static bool s_blend;
static int s_brightness;
static int s_appliedBrightness = 17;

void init() {
	powerOn(POWER_ALL);
	lcdMainOnTop();

	videoSetMode(MODE_0_3D);
	videoSetModeSub(MODE_0_2D);

	vramSetBankA(VRAM_A_TEXTURE);
	vramSetBankB(VRAM_B_TEXTURE);
	vramSetBankC(VRAM_C_SUB_BG);
	vramSetBankD(VRAM_D_TEXTURE);
	vramSetBankE(VRAM_E_TEX_PALETTE);

	glInit();
	glEnable(GL_TEXTURE_2D | GL_ANTIALIAS);
	glClearColor(10, 14, 22, 31);
	glClearPolyID(63);
	glClearDepth(GL_MAX_DEPTH);
	glViewport(0, 0, 255, 191);

	glMatrixMode(GL_PROJECTION);
	glLoadIdentity();
	gluPerspective(FOV_Y, 256.0f / 192.0f, NEAR_PLANE, FAR_PLANE);
	glMatrixMode(GL_MODELVIEW);
}

static bool s_photoRequested, s_photoFrame;
void requestPhoto() { s_photoRequested=true; }
bool photoPending() { return s_photoFrame; }

void beginFrame() {
	s_photoFrame=s_photoRequested;
	s_photoRequested=false;
	glLoadIdentity();
	s_fogOn = false;
	s_clear = DEFAULT_CLEAR;
	s_manualSort = false;
	s_blend = false;
}

void setFog(const Fog* fog) {
	s_fogOn = fog != nullptr;
	if (fog) s_fog = *fog;
}
void setClearColor(u16 rgb15) { s_clear = rgb15; }
void setScreenBrightness(int level) { s_brightness = level; }
void setManualSort(bool on) { s_manualSort = on; }

void setBlend(bool on) { s_blend = on; }

static void applyEnv() {
	static bool appliedBlend;
	if (s_blend != appliedBlend) {
		if (s_blend) glEnable(GL_BLEND);
		else glDisable(GL_BLEND);
		appliedBlend = s_blend;
	}
	glClearColor(s_clear & 31, (s_clear >> 5) & 31, (s_clear >> 10) & 31, 31);
	if (!s_fogOn) {
		glDisable(GL_FOG);
		return;
	}
	glFogShift(s_fog.shift);
	glFogOffset(s_fog.offset);
	GFX_FOG_COLOR = s_fog.color | (31 << 16);
	for (int i = 0; i < 32; i++) GFX_FOG_TABLE[i] = s_fog.table[i];
	glEnable(GL_FOG);
}

#ifdef SANOPENDREAS_DEBUG
static char s_capPath[64];
static int s_capState;   // 0 idle, 1 requested, 2 capturing

void requestCapture(const char* path) {
	strncpy(s_capPath, path, sizeof s_capPath - 1);
	s_capState = 1;
}

static void stepCapture() {
	if (s_capState == 1) {
		vramSetBankD(VRAM_D_LCD);
		REG_DISPCAPCNT = DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) | DCAP_SIZE(3) |
		                 DCAP_OFFSET(0) | DCAP_BANK(3);
		s_capState = 2;
	} else if (s_capState == 2 && !(REG_DISPCAPCNT & DCAP_ENABLE)) {
		FILE* f = fopen(s_capPath, "wb");
		if (f) {
			const u16 hdr[4] = { 'D' | 'S' << 8, 'C' | 'R' << 8, 256, 192 };
			fwrite(hdr, sizeof hdr, 1, f);
			fwrite(VRAM_D, 2, 256 * 192, f);
			fclose(f);
		}
		vramSetBankD(VRAM_D_TEXTURE);
		s_capState = 0;
	}
}
#endif

#ifdef SANOPENDREAS_ASMTEST
u32 waitTicks, presentTicks, presentVBlanks;
#endif

// Keep the DSCR layout used by tools/dsshot.mjs. Reserve a new name before
// borrowing bank D so a missing writable volume costs no capture frames.
static void savePhoto() {
	if (REG_DISPCAPCNT & DCAP_ENABLE) return;
#ifdef SANOPENDREAS_DEBUG
	if (s_capState) return;
#endif
	if (!fs::mountStorage()) return;
	static unsigned next;
	char path[48];
	FILE* file=nullptr;
	const char* volumes[]={"sd","fat"};
	for (const char* volume : volumes) {
		while (next<1000) {
			snprintf(path,sizeof path,"%s:/sanopendreas_photo%03u.dscr",volume,next);
			struct stat st;
			if (stat(path,&st)==0) { ++next; continue; }
			if (errno==ENOENT) file=fopen(path,"wb");
			break;
		}
		if (file) break;
	}
	if (!file) return;
	constexpr unsigned words=256*192/2;
	auto* buffer=static_cast<u32*>(mem::alloc(words*sizeof(u32),mem::TAG_TEMP,32));
	bool ok=false;
	if (buffer) {
		swiWaitForVBlank();
		vramSetBankD(VRAM_D_LCD);
		volatile u32* bank=reinterpret_cast<volatile u32*>(VRAM_D);
		for (unsigned i=0;i<words;++i) buffer[i]=bank[i];
		swiWaitForVBlank();
		REG_DISPCAPCNT=DCAP_ENABLE | DCAP_MODE(DCAP_MODE_A) | DCAP_SRC_A(DCAP_SRC_A_3DONLY) |
		               DCAP_SIZE(3) | DCAP_OFFSET(0) | DCAP_BANK(3);
		swiWaitForVBlank();
		const bool captured=!(REG_DISPCAPCNT & DCAP_ENABLE);
		REG_DISPCAPCNT=0;
		// Swap in place to avoid a second 96 KiB allocation.
		for (unsigned i=0;i<words;++i) {
			const u32 pixel=bank[i];
			bank[i]=buffer[i];
			buffer[i]=pixel;
		}
		swiWaitForVBlank();
		vramSetBankD(VRAM_D_TEXTURE);
		const u16 hdr[]={'D' | 'S'<<8,'C' | 'R'<<8,256,192};
		ok=captured && fwrite(hdr,sizeof hdr,1,file)==1 && fwrite(buffer,sizeof(u32),words,file)==words;
		mem::free(buffer);
	}
	if (fclose(file) || !ok) remove(path);
	else ++next;
}

bool canRepeatFrame() {
#ifdef SANOPENDREAS_DEBUG
	if (s_capState) return false;
#endif
	return !s_photoRequested && !s_photoFrame;
}

void endFrame() {
	glFlush(s_manualSort ? GL_TRANS_MANUALSORT : 0);
#ifdef SANOPENDREAS_ASMTEST
	const u32 waitStart = timing::ticks();
#endif
	swiWaitForVBlank();
#ifdef SANOPENDREAS_ASMTEST
	presentTicks = timing::ticks();
	presentVBlanks = timing::vblanks();
	waitTicks = presentTicks - waitStart;
#endif
	if (s_appliedBrightness != s_brightness) {
		::setBrightness(3, s_brightness);
		s_appliedBrightness = s_brightness;
	}
	applyEnv();   // ~20 scanlines before the engine starts rendering the new frame
#ifdef SANOPENDREAS_DEBUG
	if (s_capState) stepCapture();
#endif
	if (s_photoFrame) savePhoto();
}

bool textureUploadWindow() {
	const u16 vc = REG_VCOUNT;
	return vc >= 192 && vc < 202;   // the last copy can take ~8 lines (DEBUG, map textures)
}

// z/w of the libnds frustum: (f+n)/(f-n) - 2fn / ((f-n) d); depth = z/w*0x4000 + 0x3FFF
int depth15(float dist, float N) {
	constexpr float F = FAR_PLANE;
	if (dist < N) dist = N;
	const float ndc = (F + N) / (F - N) - 2.0f * F * N / ((F - N) * dist);
	int d = (int)(ndc * 16384.0f) + 0x3FFF;
	return d < 0 ? 0 : d > 0x7FFF ? 0x7FFF : d;
}

float distForDepth15(int depth, float N) {
	constexpr float F = FAR_PLANE;
	const float ndc = (float)(depth - 0x3FFF) / 16384.0f;
	const float den = (F + N) - ndc * (F - N);
	return den <= 0.0f ? 1e9f : 2.0f * F * N / den;
}

}
