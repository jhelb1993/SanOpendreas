#pragma once
#include "engine/input_bits.h"

// The first 15 bits match SA:MP. YES, NO and CTRL_BACK share one selector.
enum {
    PAD_ACTION=1, PAD_CROUCH=2, PAD_FIRE=4, PAD_SPRINT=8, PAD_ENTER=16,
    PAD_JUMP=32, PAD_LOOK_RIGHT=64, PAD_AIM=128, PAD_LOOK_LEFT=256,
    PAD_BEHIND=512, PAD_WALK=1024, PAD_UP=2048, PAD_DOWN=4096,
    PAD_LEFT=8192, PAD_RIGHT=16384, PAD_YES=65536, PAD_NO=131072, PAD_BACK=262144
};
static inline unsigned pc_touch_key(unsigned x,unsigned y,unsigned w,unsigned h) {
    static const unsigned cells[12]={
        PAD_YES,PAD_NO,PAD_BACK,PAD_ACTION,
        PAD_LOOK_LEFT,PAD_BEHIND,PAD_LOOK_RIGHT,PAD_CROUCH,
        PAD_LEFT,PAD_UP,PAD_DOWN,PAD_RIGHT
    };
    return x<w && y<h ? cells[(y*3/h)*4+x*4/w] : 0;
}
#ifdef __cplusplus
extern "C" {
#endif
void pc_sample_pad(unsigned held,unsigned extra,float x,float y,float rx,float ry);
int pc_pad_value(int pad,int button);
int pc_script_panel(void);
#ifdef __cplusplus
}
#endif
