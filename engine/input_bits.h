#ifndef SANOPENDREAS_INPUT_BITS_H
#define SANOPENDREAS_INPUT_BITS_H

#include <stdint.h>

// Backend-neutral logical buttons. The DS maps its physical keys to these
// bits; desktop keyboard/mouse maps to the same gameplay actions.
enum sa_input_bit {
	SA_INPUT_PRIMARY = 1u << 0, SA_INPUT_SECONDARY = 1u << 1,
	SA_INPUT_SCREEN = 1u << 2, SA_INPUT_PAUSE = 1u << 3,
	SA_INPUT_RIGHT = 1u << 4, SA_INPUT_LEFT = 1u << 5,
	SA_INPUT_UP = 1u << 6, SA_INPUT_DOWN = 1u << 7,
	SA_INPUT_AIM = 1u << 8, SA_INPUT_WALK = 1u << 9,
	SA_INPUT_JUMP = 1u << 10, SA_INPUT_INTERACT = 1u << 11,
	SA_INPUT_TOUCH = 1u << 12, SA_INPUT_HORN = 1u << 13,
	SA_INPUT_NOSE_DOWN = 1u << 14, SA_INPUT_NOSE_UP = 1u << 15,
	SA_INPUT_DUCK = 1u << 16
};

#endif
