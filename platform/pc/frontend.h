#pragma once
#ifdef __cplusplus
extern "C" {
#endif
enum pc_front_button { FRONT_UP=1, FRONT_DOWN=2, FRONT_OK=4, FRONT_BACK=8, FRONT_LEFT=16, FRONT_RIGHT=32, FRONT_DELETE=64 };
enum pc_front_choice { FRONT_WAIT, FRONT_GAME, FRONT_YOLO, FRONT_MP, FRONT_QUIT };
void pc_front_open(const char* root);
int pc_front_frame(unsigned pressed,float seconds,int width,int height);
#if defined(__SWITCH__) || defined(PC_PORTMASTER) || defined(__ANDROID__)
void pc_front_loading(int w,int h,const char* label,int stage,int stages);
#endif
void pc_front_close(void);
#ifdef __cplusplus
}
#endif
