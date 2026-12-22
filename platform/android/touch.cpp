#include "touch.h"
#include "platform/pc/hud.h"
#include "platform/pc/checkpoints.h"
#include "platform/pc/frontend.h"
#include "engine/input_bits.h"
#include "platform/pc/gameplay.h"
#include "platform/pc/multiplayer.h"
#include <GL/gl.h>
#include <cmath>

float pc_text_width(const char*,float,unsigned);
void pc_menu_text(const char*,float,float,float,unsigned);

namespace {
enum Control { Stick=-2, Look, Fire, Aim, Jump, Sprint, Enter, Duck, Next, Chat, Reload };
constexpr float stickX=185,stickY=320;
struct Button { float right,y; unsigned bit; const char* label; const char* car; };
constexpr Button buttons[]={
    {170,411,SA_INPUT_PRIMARY,"FIRE","AIM+FIRE"},
    {268,411,SA_INPUT_AIM,"AIM","AIM"},
    {72,322,SA_INPUT_JUMP,"JUMP","H-BRAKE"},
    {170,322,SA_INPUT_SECONDARY,"RUN","GAS"},
    {72,233,SA_INPUT_INTERACT,"ENTER","EXIT"},
    {170,233,SA_INPUT_DUCK,"DUCK","HORN"},
    {366,411,0,"NEXT","NEXT"},
    {268,322,0,"CHAT","CHAT"},
    {268,233,0,"RELOAD","RELOAD"}
};
static_assert(sizeof buttons/sizeof *buttons==Reload+1);
struct Finger { bool active; SDL_FingerID id; int control; float x,y; };
Finger fingers[10];
unsigned taps;
void box(float x,float y,float w,float h,bool down) {
    glDisable(GL_TEXTURE_2D);
    if (down) glColor4ub(33,138,111,195);
    else glColor4ub(12,22,32,144);
    glRectf(x-w/2,y-h/2,x+w/2,y+h/2);
}
}
void touch_reset() {
    for (auto& f:fingers) f.active=false;
    taps=0;
}
void touch_event(const SDL_TouchFingerEvent* e,int width,int height,int* mx,int* my) {
    if (!height || !width) return;
    const float w=540.f*width/height,x=w*e->x,y=540*e->y;
    if (checkpoints::active()) {
        touch_reset();
        if (e->type!=SDL_FINGERDOWN) return;
        if (fabsf(x-w/2)>250 || y<94 || y>=406) checkpoints::input(FRONT_BACK);
        else {
            checkpoints::touch(1+unsigned((y-94)/39));
            checkpoints::input(FRONT_OK);
        }
        return;
    }
    for (auto& f:fingers) if (f.active && f.id==e->fingerId) {
        if (e->type==SDL_FINGERUP) f.active=false;
        else if (f.control==Look || f.control==Fire || f.control==Aim) {
            *mx+=lroundf(e->dx*w*2);
            *my+=lroundf(e->dy*1080);
        }
        f.x=x; f.y=y;
        return;
    }
    if (e->type!=SDL_FINGERDOWN) return;
    for (auto& f:fingers) if (!f.active) {
        f={true,e->fingerId,fabsf(x-stickX)<116 && fabsf(y-stickY)<116 ? Stick : Look,x,y};
        for (int i=0;i<int(sizeof buttons/sizeof *buttons);++i) {
            const auto& b=buttons[i];
            if (fabsf(w-x-b.right)>47 || fabsf(y-b.y)>42) continue;
            if (i==Chat && !mp_playing()) {
                if (pc_phone_prompt()) {
                    f.control=Chat;
                    taps|=SA_INPUT_WALK;
                    return;
                }
                if (!pc_weapon_yolo()) pc_request_save();
                touch_reset();
                return;
            }
            f.control=i;
            taps|=b.bit;
            if (i==Next) pc_weapon_cycle(1);
            if (i==Reload) pc_weapon_reload();
            if (i==Chat) { mp_chat_open(); touch_reset(); }
            break;
        }
        return;
    }
}
unsigned touch_buttons(int driving,float* steeringX) {
    unsigned bits=taps;
    taps=0;
    for (const auto& f:fingers) if (f.active) {
        if (f.control==Stick) {
            if (driving) {
                const float x=f.x-stickX;
                *steeringX=copysignf(fminf(1.f,fmaxf(0.f,(fabsf(x)-25.f)/(54.f-25.f))),x);
            }
            if (f.x<stickX-25) bits|=SA_INPUT_LEFT;
            if (f.x>stickX+25) bits|=SA_INPUT_RIGHT;
            if (f.y<stickY-25) bits|=SA_INPUT_UP;
            if (f.y>stickY+25) bits|=SA_INPUT_DOWN;
        } else if (f.control==Chat) bits|=SA_INPUT_WALK;
        else if (f.control>=0) bits|=buttons[f.control].bit;
    }
    // Keep the other thumb free for steering. The touch drag still sets the aim direction.
    if (driving && (bits&SA_INPUT_PRIMARY)) bits|=SA_INPUT_AIM;
    if (driving && (bits&SA_INPUT_DUCK)) bits=(bits&~SA_INPUT_DUCK)|SA_INPUT_HORN;
    if (driving && (bits&SA_INPUT_SECONDARY)) bits=(bits&~SA_INPUT_SECONDARY)|SA_INPUT_UP;
    return bits;
}
void touch_draw(int width,int height,int driving) {
    if (checkpoints::active()) return;
    if (!width || !height) return;
    float w=540.f*width/height;
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_TRANSFORM_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_FOG);
    glDisable(GL_ALPHA_TEST);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix(); glLoadIdentity(); glOrtho(0,w,540,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix(); glLoadIdentity();
    box(stickX,stickY,154,154,false);
    float dx=0,dy=0;
    for (const auto& f:fingers) if (f.active && f.control==Stick) {
        dx=f.x-stickX; dy=f.y-stickY;
        float scale=54/fmaxf(54,hypotf(dx,dy));
        dx*=scale; dy*=scale;
    }
    box(stickX+dx,stickY+dy,46,46,true);
    for (int i=0;i<int(sizeof buttons/sizeof *buttons);++i) {
        const bool phone=i==Chat && pc_phone_prompt();
        if (i==Chat && !phone && !mp_playing() && (pc_weapon_yolo() || driving)) continue;
        const auto& b=buttons[i];
        bool down=false;
        for (const auto& f:fingers) if (f.active && f.control==i) down=true;
        box(w-b.right,b.y,88,66,down);
        const char* label=phone ? "PHONE" : i==Chat && !mp_playing() ? "SAVE" : driving ? b.car : b.label;
        pc_menu_text(label,w-b.right-pc_text_width(label,13,~0u)/2,b.y-9,13,0xffffff);
    }
    glPopMatrix(); glMatrixMode(GL_PROJECTION); glPopMatrix(); glPopAttrib();
}
