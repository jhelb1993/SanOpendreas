#pragma once

#include <stdint.h>

struct FrameSkip {
	enum Mode : uint8_t { Off, Auto, One, Two, Count };
	static Mode cycle(Mode current, int direction) {
		return Mode((current + (direction < 0 ? Count-1 : 1)) % Count);
	}

	// Only a submitted gameplay frame can schedule repeats. A transition
	// or a mode change cancels any repeats left over from the previous scene.
	bool draw(Mode mode, bool gameplay, uint32_t vblank) {
		if (!gameplay || mode!=previous) {
			remaining=0;
			afterDraw=false;
		}
		previous=mode;
		if (afterDraw && mode==Auto && vblank-start>=3) remaining=1;
		afterDraw=false;
		if (remaining) {
			--remaining;
			return false;
		}
		if (gameplay) {
			start=vblank;
			afterDraw=true;
			remaining=mode==Two ? 2 : mode==One ? 1 : 0;
		}
		return true;
	}

private:
	Mode previous=Off;
	uint8_t remaining=0;
	bool afterDraw=false;
	uint32_t start=0;
};
