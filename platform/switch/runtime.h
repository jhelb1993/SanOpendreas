#pragma once
#define NX_ROOT "sdmc:/switch/sanopendreas/"
void nx_init(void);
int nx_load_gl(void);
void nx_keyboard_tick(void);
void nx_keyboard_close(void);
int nx_editor_limit(void);
void nx_editor_submit(const char* text);
