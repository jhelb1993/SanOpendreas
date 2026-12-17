#pragma once
#include "game/text/gxt.h"

namespace hud_names {
enum NameState { NAME_DONT_SHOW, NAME_FADE_IN, NAME_SHOW, NAME_FADE_OUT, NAME_SWITCH };

// NAME_* fade machine used by both zone and vehicle names; dt = ms this frame
inline int nameFsm(int& state, int& timer, int& fade, const GxtChar* req,
                   const GxtChar*& last, const GxtChar*& show, int& otherState, int dt) {
	if (!req) {
		state = NAME_DONT_SHOW;
		timer = fade = 0;
		last = nullptr;
		return -1;
	}
	if (req != last) {
		switch (state) {
		case NAME_DONT_SHOW:
			state = NAME_FADE_IN;
			timer = fade = 0;
			show = req;
			if (otherState == NAME_SHOW || otherState == NAME_FADE_IN) otherState = NAME_FADE_OUT;
			break;
		default:
			state = NAME_SWITCH;
			timer = 0;
			break;
		}
		last = req;
	}
	if (state == NAME_DONT_SHOW) return -1;
	int alpha;
	switch (state) {
	case NAME_SHOW:
		if (timer > 3000) { state = NAME_FADE_OUT; fade = 1000; }
		alpha = 255;
		break;
	case NAME_FADE_IN:
		fade += dt;
		if (fade > 1000) { fade = 1000; state = NAME_SHOW; }
		alpha = fade * 255 / 1000;
		break;
	case NAME_FADE_OUT:
		fade -= dt;
		if (fade < 0) { state = NAME_DONT_SHOW; fade = 0; }
		alpha = fade * 255 / 1000;
		break;
	case NAME_SWITCH:
		fade -= dt;
		if (fade < 0) { timer = 0; state = NAME_FADE_IN; fade = 0; show = req; }
		alpha = fade * 255 / 1000;
		break;
	default:
		alpha = 0;
	}
	timer += dt;
	return alpha;
}
}
