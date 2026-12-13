#include "game/intro.h"

#include <nds.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "hud/hud.h"
#include "mem/mem.h"
#include "platform/input.h"
#include "platform/timing.h"

namespace intro {

struct DvidHeader {
	u32 magic;
	u16 version, w, h, fps, reserved;
	u32 numFrames, audioRate;
	u16 palette[256];
};

static constexpr u32 RING_BYTES = 65536;
static constexpr u32 VBLANK_TICKS = 263 * 2130; // bus cycles per DS refresh

static bool queueAudio(FILE* f, u8* ring, u32& pos, u32 frameBytes) {
	u32 bytes;
	if (fread(&bytes, sizeof bytes, 1, f) != 1 || bytes > frameBytes) return false;
	// Pad the last short PCM block so looping DMA never replays old samples.
	while (frameBytes) {
		const u32 space = RING_BYTES - pos;
		const u32 n = frameBytes < space ? frameBytes : space;
		const u32 read = bytes < n ? bytes : n;
		if (fread(ring + pos, 1, read, f) != read) return false;
		if (read < n) memset(ring + pos + read, 0, n - read);
		DC_FlushRange(ring + pos, n);
		pos = (pos + n) % RING_BYTES;
		bytes -= read;
		frameBytes -= n;
	}
	return true;
}

static bool playDvid(const char* path) {
	FILE* f = fopen(path, "rb");
	if (!f) return false;
	DvidHeader dh;
	if (fread(&dh, sizeof dh, 1, f) != 1 || memcmp(&dh.magic, "DVID", 4) ||
	    dh.version != 1 || dh.w != 256 || dh.h != 256 || !dh.numFrames ||
	    !dh.fps || dh.fps > 60 || !dh.audioRate || dh.audioRate > 65535) {
		fclose(f);
		return false;
	}
	hud::log("intro %s: %uf %ufps %uHz", path, (unsigned)dh.numFrames, (unsigned)dh.fps, (unsigned)dh.audioRate);
	const u32 frameBytes = (u32)dh.w * dh.h;
	// The ARM7 sound timer runs at half the bus clock. Match its rounded
	// reload value so picture deadlines follow actual PCM playback.
	const u32 period = -TIMER_FREQ_SHIFT((int)dh.audioRate, 1, 1);
	const u32 frameTicks = (2 * period * dh.audioRate + dh.fps / 2) / dh.fps;
	const u32 pcmBytes = 2 * ((dh.audioRate + dh.fps - 1) / dh.fps);
	if (pcmBytes * 3 > RING_BYTES) {
		fclose(f);
		return false;
	}
	// both buffers only live while the movie plays: scratch, released on return.
	mem::Scratch scratch;
	u8* pixels = (u8*)scratch.alloc(frameBytes);
	u8* ring = (u8*)scratch.alloc(RING_BYTES); // ~1.5s @ 22050Hz
	if (!pixels || !ring) {
		fclose(f);
		return false;
	}
	// Silence any unread tail if the first storage read stalls.
	memset(ring, 0, RING_BYTES);
	u32 wr = 0;
	if (!queueAudio(f, ring, wr, pcmBytes)) {
		fclose(f);
		return false;
	}
	soundEnable();
	int achan = -1;

	// Boot only, before any GX textures are resident. Bank A holds two
	// 256x256 indexed BG3 pages. Never remap the bank during scanout.
	const u32 savedDisplay = REG_DISPCNT;
	swiWaitForVBlank();
	vramSetBankA(VRAM_A_MAIN_BG);
	REG_BG3PA = 1 << 8;
	REG_BG3PB = REG_BG3PC = 0;
	REG_BG3PD = (dh.h << 8) / 192;
	REG_BG3X = 0;
	REG_BG3Y = REG_BG3PD / 2;
	memcpy(BG_PALETTE, dh.palette, sizeof dh.palette);

	// The DVID order is PCM[i], picture[i], PCM[i+1]. Read one block
	// ahead so the channel starts with two blocks already visible to DMA.
	u32 deadline = 0;
	bool start = true;
	bool ok = true;
	for (u32 i = 0; i < dh.numFrames; i++) {
		if (fread(pixels, 1, frameBytes, f) != frameBytes) { ok = false; break; }
		const bool more = i + 1 < dh.numFrames;
		// If storage stalled beyond the buffered audio, restart at the next
		// block instead of writing behind DMA and waiting a full ring turn.
		const u32 refillBy = deadline + frameTicks - VBLANK_TICKS;
		const bool stalled = !start && more && (s32)(timing::ticks() - refillBy) >= 0;
		if (stalled) {
			if (achan >= 0) soundKill(achan);
			achan = -1;
			wr = 0;
		}
		if (more && !queueAudio(f, ring, wr, pcmBytes)) { ok = false; break; }

		// Copy to the hidden page, then flip only the bitmap base at VBlank.
		const u32 page = i & 1;
		DC_FlushRange(pixels, frameBytes);
		dmaCopyWords(3, pixels, BG_GFX + page * (frameBytes / sizeof(u16)), frameBytes);
		do {
			swiWaitForVBlank();
		} while (!start && (s32)(deadline - timing::ticks()) > (s32)(VBLANK_TICKS / 2));
		REG_BG3CNT = BG_BMP8_256x256 | BG_BMP_BASE(page * 4);
		if (!i) videoSetMode(MODE_5_2D | DISPLAY_BG3_ACTIVE);
		if (start) {
			achan = soundPlaySample(ring, SoundFormat_16Bit, RING_BYTES, (u16)dh.audioRate,
			                        127, 64, true, 0);
			deadline = timing::ticks();
		}
		deadline += frameTicks;
		start = stalled;

		input::poll();
		if (i > 10 && (input::get().down & (input::PRIMARY | input::SECONDARY | input::PAUSE | input::JUMP | input::INTERACT |
		                                  input::WALK | input::AIM | input::UP | input::DOWN | input::LEFT | input::RIGHT)))
			break;
		if (!more)
			while ((s32)(deadline - timing::ticks()) > (s32)(VBLANK_TICKS / 2))
				swiWaitForVBlank();
	}

	if (achan >= 0) soundKill(achan);
	swiWaitForVBlank();
	vramSetBankA(VRAM_A_TEXTURE);
	REG_DISPCNT = savedDisplay;
	fclose(f);
	return ok;
}

bool play(const char* path) { return playDvid(path); }

}
