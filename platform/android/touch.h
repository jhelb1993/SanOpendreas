#pragma once
#include <SDL.h>
#ifdef __cplusplus
extern "C" {
#endif
void touch_reset(void);
void touch_event(const SDL_TouchFingerEvent* event,int width,int height,int* mx,int* my);
unsigned touch_buttons(int driving,float* steeringX);
void touch_draw(int width,int height,int driving);
unsigned touch_front(float x,float y);
int touch_editing(void);
#ifdef __cplusplus
}
#endif
