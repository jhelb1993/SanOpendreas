#include "actors.h"
#include <pspkernel.h>
#include <psppower.h>
#include <pspctrl.h>
#include <pspdebug.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspgum.h>
#include <cmath>
#include <initializer_list>

PSP_MODULE_INFO("SanOpendreas",0,0,1);
PSP_MAIN_THREAD_ATTR(PSP_THREAD_ATTR_USER | PSP_THREAD_ATTR_VFPU);
PSP_HEAP_SIZE_KB(11264);

static volatile bool quit;
static int exitGame(int,int,void*) { quit=true; return 0; }
static int callbacks(SceSize,void*) {
    sceKernelRegisterExitCallback(sceKernelCreateCallback("Home",exitGame,nullptr));
    sceKernelSleepThreadCB();
    return 0;
}

alignas(64) static unsigned list[128*1024];
static const vw_place* current;
void publish(void* ptr,unsigned bytes) {
    sceKernelDcacheWritebackRange(ptr,(bytes+63)&~63u);
}
static const void* bound;
static void bindTexture(const Record* tex,const void* pixels) {
    if (bound==pixels) return;
    if (pixels) {
        if (!bound) sceGuEnable(GU_TEXTURE_2D);
        sceGuTexImage(0,tex->width,tex->height,tex->width,pixels);
    } else sceGuDisable(GU_TEXTURE_2D);
    bound=pixels;
}
void submit(const vw_place& p,const Vertex* v,const Batch& b,const uint16_t* indices,
            const Record* tex,const void* pixels) {
    if (current!=&p) {
        alignas(16) ScePspFMatrix4 matrix;
        memcpy(&matrix,p.matrix,sizeof matrix);
        sceGumLoadMatrix(&matrix);
        current=&p;
    }
    bindTexture(tex,pixels);
    sceGuColor(b.colour);
    sceGumDrawArray(GU_TRIANGLES,GU_TEXTURE_32BITF|GU_VERTEX_32BITF|(indices ? GU_INDEX_16BIT : 0)|GU_TRANSFORM_3D,
                    b.count,indices,v);
}

void street::body(const vw_place& p,const BodyVertex* v,const Batch& b,const uint16_t* ids,
                  const Record* tex,const void* pixels) {
    if (current!=&p) {
        alignas(16) ScePspFMatrix4 matrix;
        memcpy(&matrix,p.matrix,sizeof matrix);
        sceGumLoadMatrix(&matrix);
        current=&p;
    }
    bindTexture(tex,pixels);
    sceGumDrawArray(GU_TRIANGLES,GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_INDEX_16BIT|GU_TRANSFORM_3D,
                    b.count,ids,v);
}
void street::shadow(const vw_place& p,bool car) {
    struct Point { unsigned rgba; float x,y,z; };
    auto v=static_cast<Point*>(sceGuGetMemory(18*sizeof(Point)));
    v[0]={0xa5161110,0,.028f,0};
    for (int i=0;i<=16;i++) {
        float t=i*.39269908f;
        v[1+i]={0x00161110,cosf(t)*(car ? 1.95f : .66f),.028f,sinf(t)*(car ? 3.9f : .55f)};
    }
    alignas(16) ScePspFMatrix4 matrix;
    memcpy(&matrix,p.matrix,sizeof matrix);
    sceGumLoadMatrix(&matrix);
    current=&p;
    bindTexture(nullptr,nullptr);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuDepthMask(GU_TRUE);
    sceGumDrawArray(GU_TRIANGLE_FAN,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,18,nullptr,v);
    sceGuDepthMask(GU_FALSE);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_ALPHA_TEST);
}

// Small camera-facing particles in world space. Keep depth testing so
// nearby cover hides the flash and sparks, and leave the Z buffer intact.
void street::effect(const Camera& c,Point at,Effect kind,float life) {
    struct Particle { unsigned colour; float x,y,z; };
    auto points=static_cast<Particle*>(sceGuGetMemory(18*sizeof(Particle)));
    float s=sinf(c.yaw),co=cosf(c.yaw),sp=sinf(c.pitch),cp=cosf(c.pitch);
    int count=0;
    auto vertex=[&](float x,float y,unsigned colour) {
        points[count++]={colour,at.x+co*x-s*sp*y,at.y+cp*y,at.z+s*x+co*sp*y};
    };
    float age=1-life;
    unsigned alpha=unsigned(240*life)<<24;
    bool lamp=kind==RedLamp || kind==BlueLamp;
    unsigned rgb=kind==RedLamp ? 0x3030ff : kind==BlueLamp ? 0xff6611 : kind==Flash ? 0x8affff : kind==Spark ? 0x44ccff : kind==Dust ? 0xa1b9cf : 0x3434bf;
    if (kind==Smoke || kind==Flame || kind==Blast) {
        bool smoke=kind==Smoke,blast=kind==Blast;
        float r=smoke ? .29f+age*.77f : blast ? .7f+age*2.1f : .15f+life*.35f;
        float height=r*(kind==Flame ? 1.65f : 1);
        unsigned core=smoke ? 0x302e2b : life>.55f ? 0xb9ffff : 0x008aff;
        unsigned edge=smoke ? 0x504d49 : 0x0015df;
        unsigned opacity=unsigned((smoke ? 152 : 255)*life)<<24;
        for (int i=0;i<6;i++) {
            float a=i*1.047198f;
            vertex(0,0,opacity|core);
            vertex(cosf(a)*r,sinf(a)*height,edge);
            vertex(cosf(a+1.047198f)*r,sinf(a+1.047198f)*height,edge);
        }
    } else for (int i=0;i<6;i++) {
        float x=cosf(i*1.047198f+.3f),y=sinf(i*1.047198f+.3f);
        float r=kind==Flash ? 0 : age*(kind==Spark ? .32f : .16f);
        float w=kind==Flash ? .058f : kind==Dust ? .064f : .022f;
        float len=lamp ? .24f : kind==Flash ? (i%2 ? .11f : .18f)*life : kind==Spark ? .13f : .09f;
        float drift=kind==Dust ? .18f*age : kind==Flash ? 0 : -.15f*age*age;
        vertex(x*r-y*w,y*r+x*w+drift,alpha|rgb);
        vertex(x*r+y*w,y*r-x*w+drift,alpha|rgb);
        vertex(x*(r+len),y*(r+len)+drift,rgb);
    }
    current=nullptr;
    sceGumLoadIdentity();
    bindTexture(nullptr,nullptr);
    sceGuDisable(GU_ALPHA_TEST);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    sceGuDepthMask(GU_TRUE);
    sceGumDrawArray(GU_TRIANGLES,GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_3D,count,nullptr,points);
    sceGuDepthMask(GU_FALSE);
    sceGuDisable(GU_BLEND);
    sceGuEnable(GU_ALPHA_TEST);
}

static void combatHud(float yaw) {
    auto& w=street::combat();
    struct Pixel { unsigned colour; short x,y,z,pad; };
    auto list=static_cast<Pixel*>(sceGuGetMemory(448*sizeof(Pixel)));
    int n=0;
    auto box=[&](int x,int y,int width,int height,unsigned colour) {
        list[n++]={colour,short(x),short(y),0,0};
        list[n++]={colour,short(x+width),short(y+height),0,0};
    };
    const unsigned white=0xfff8f8f8,gold=0xff57bdff;
    const unsigned black=0xff080809;
    alignas(64) static uint16_t radar[4096];
    auto h=street::hud(yaw,radar);
    publish(radar,sizeof radar);
    sceGuDisable(GU_DEPTH_TEST);
    sceGuEnable(GU_BLEND);
    sceGuBlendFunc(GU_ADD,GU_SRC_ALPHA,GU_ONE_MINUS_SRC_ALPHA,0,0);
    struct Sprite { float u,v; unsigned colour; float x,y,z; };
    const Record texture{0,0,0,64,64};
    const int flags=GU_TEXTURE_32BITF|GU_COLOR_8888|GU_VERTEX_32BITF|GU_TRANSFORM_2D;
    auto image=[&](const void* pixels,float x,float y,float size) {
        auto v=static_cast<Sprite*>(sceGuGetMemory(2*sizeof(Sprite)));
        v[0]={0,0,0xffffffff,x,y,0};
        v[1]={64,64,0xffffffff,x+size,y+size,0};
        bindTexture(&texture,pixels);
        sceGuDrawArray(GU_SPRITES,flags,2,nullptr,v);
    };
    image(radar,12,188,72);
    image(h.icon,339,6,42);

    // 5 clock, 9 balance and 4 ammo glyphs, four outline passes and fill.
    auto text=static_cast<Sprite*>(sceGuGetMemory(18*5*2*sizeof(Sprite)));
    int count=0;
    auto glyph=[&](int id,float x,float y,float width,float height,unsigned colour) {
        float u=id%4*16,v=id/4*20;
        text[count++]={u,v,colour,x,y,0};
        text[count++]={u+15,v+19,colour,x+width,y+height,0};
    };
    for (int pass=0;pass<5;pass++) {
        int x=469+(pass==0)-(pass==1),y=7+(pass==2)-(pass==3);
        auto number=[&](unsigned value,int digits,int right,int top,int width,int height,unsigned colour) {
            for (int i=1;i<=digits;i++,value/=10)
                glyph(value%10,right-i*width,top,width,height,pass==4 ? colour : black);
        };
        number(h.minutes/60,2,x-36,y,14,19,white);
        glyph(10,x-36,y,8,19,pass==4 ? white : black);
        number(h.minutes%60,2,x,y,14,19,white);
        number(w.money,8,x,y+18,9,15,0xff579d56);
        glyph(11,x-81,y+18,9,15,pass==4 ? 0xff579d56 : black);
        if ((!street::driving() || w.aiming || w.reloading) && w.selected) {
            number(w.reserve,2,x-113,y+38,8,12,white);
            number(w.ammo,2,x-91,y+38,8,12,w.reloading ? gold : white);
        }
    }
    bindTexture(&texture,h.digits);
    sceGuDrawArray(GU_SPRITES,flags,count,nullptr,text);
    if (!h.busted && h.stunt.kind!=street::Balance::None) {
        const auto& run=h.stunt;
        const char* label=run.kind==street::Balance::Wheelie ? "WHEELIE" : "STOPPIE";
        // Two texture batches. Nine letters, then MM:SS, metres and cash.
        for (int batch=0;batch<2;batch++) {
            text=static_cast<Sprite*>(sceGuGetMemory(17*5*2*sizeof(Sprite)));
            count=0;
            for (int pass=0;pass<5;pass++) {
                int x=116+(pass==0)-(pass==1),y=237+(pass==2)-(pass==3);
                unsigned ink=pass==4 ? white : black;
                auto letter=[&](char ch,int at) {
                    for (int i=0;street::StuntLetters[i];i++)
                        if (street::StuntLetters[i]==ch) glyph(i,x+at,y,10,15,pass==4 ? gold : black);
                };
                if (!batch) {
                    for (int i=0;label[i];i++) letter(label[i],10*i);
                    letter('M',172);
                } else {
                    auto digits=[&](unsigned value,int at,int minimum) {
                        do {
                            at-=9;
                            glyph(value%10,x+at,y,9,15,ink);
                            value/=10;
                        } while (--minimum>0 || value);
                    };
                    unsigned seconds=unsigned(fminf(run.seconds,5999));
                    digits(seconds/60,98,2);
                    glyph(10,x+98,y,6,15,ink);
                    digits(seconds%60,122,2);
                    digits(unsigned(fminf(run.metres,99999)),171,1);
                    if (run.cash) {
                        glyph(11,x+190,y,9,15,pass==4 ? 0xff579d56 : black);
                        int right=208;
                        for (unsigned v=run.cash;v>=10;v/=10) right+=9;
                        digits(run.cash,right,1);
                    }
                }
            }
            bindTexture(&texture,batch ? h.digits : h.letters);
            sceGuDrawArray(GU_SPRITES,flags,count,nullptr,text);
        }
    }
    if (h.busted) {
        bindTexture(&texture,h.busted);
        text=static_cast<Sprite*>(sceGuGetMemory(60*sizeof(Sprite)));
        count=0;
        for (int pass=0;pass<5;pass++) for (int j=0;j<6;j++)
            glyph(j,150+j*30+2*((pass==0)-(pass==1)),111+2*((pass==2)-(pass==3)),30,42,
                  pass==4 ? 0xffffbb70 : black);
        sceGuDrawArray(GU_SPRITES,flags,count,nullptr,text);
    }
    bindTexture(nullptr,nullptr);
    sceGuDisable(GU_BLEND);
    box(388,42,81,8,black);
    box(390,44,77,4,0xff191946);
    if (w.health) box(390,44,(77*w.health+99)/100,4,0xff3030c8);
    if (street::driving()) {
        box(341,46,38,6,black);
        if (h.condition) box(342,47,(36*h.condition+999)/1000,4,h.condition<250 ? 0xff3030c8 : gold);
    }
    if ((!street::driving() || w.aiming || w.reloading) && w.selected) box(357,50,4,2,white);

    // Two nested arrowheads at the player, north marker on the rim.
    auto arrow=static_cast<Pixel*>(sceGuGetMemory(12*sizeof(Pixel)));
    float s=sinf(h.heading),c=cosf(h.heading);
    int k=0;
    for (int size:{8,5}) {
        auto point=[&](float x,float y) {
            arrow[k++]={size==8 ? black : white,short(roundf(48+c*x-s*y)),short(roundf(224+s*x+c*y)),0,0};
        };
        for (int side:{-1,1}) {
            point(0,-size); point(side*size*.73f,size*.75f); point(0,size*.28f);
        }
    }
    sceGuDrawArray(GU_TRIANGLES,GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,k,nullptr,arrow);
    int nx=48-roundf(34*sinf(yaw)),ny=224-roundf(34*cosf(yaw));
    box(nx-5,ny-5,11,11,black);
    for (int i=-3;i<=3;i++) box(nx+i,ny+i,1,2,white);
    box(nx-3,ny-3,1,7,white); box(nx+3,ny-3,1,7,white);
    for (unsigned i=0;i<h.stars;i++) {
        int x=462-i*15;
        constexpr int half[]={0,1,1,6,5,4,3,3,4,4,5};
        for (int j=0;j<11;j++) box(x-half[j]-1,53+j,half[j]*2+3,3,black);
        for (int j=0;j<11;j++) {
            int gap=j>7 ? j-7 : 0;
            box(x-half[j],54+j,half[j]+1-gap,1,gold);
            box(x+gap,54+j,half[j]+1-gap,1,gold);
        }
    }
    if (w.aiming || w.hit || w.flash) {
        unsigned colour=w.hit ? 0xff4040ff : w.locked ? 0xff70ff84 : white;
        int gap=w.flash ? 8 : 4;
        for (int side:{-1,1}) {
            int a=side<0 ? -gap-4 : gap;
            box(240+a,135,4,2,colour);
            box(239,136+a,2,4,colour);
        }
    }
    sceGuDrawArray(GU_SPRITES,GU_COLOR_8888|GU_VERTEX_16BIT|GU_TRANSFORM_2D,n,nullptr,list);
    sceGuEnable(GU_DEPTH_TEST);
}

static void graphics() {
    sceGuInit();
    sceGuStart(GU_DIRECT,list);
    // Two 512x272 colour buffers and one 16-bit depth buffer in EDRAM.
    sceGuDrawBuffer(GU_PSM_8888,nullptr,512);
    sceGuDispBuffer(480,272,(void*)0x88000,512);
    sceGuDepthBuffer((void*)0x110000,512);
    sceGuOffset(2048-240,2048-136);
    sceGuViewport(2048,2048,480,272);
    sceGuScissor(0,0,480,272);
    sceGuEnable(GU_SCISSOR_TEST);
    sceGuDepthRange(65535,0);
    sceGuDepthFunc(GU_GEQUAL);
    sceGuEnable(GU_DEPTH_TEST);
    sceGuShadeModel(GU_SMOOTH);
    sceGuEnable(GU_CLIP_PLANES);
    sceGuEnable(GU_ALPHA_TEST);
    sceGuAlphaFunc(GU_GREATER,96,255);
    sceGuTexMode(GU_PSM_4444,0,0,1);
    sceGuTexFunc(GU_TFX_MODULATE,GU_TCC_RGBA);
    sceGuTexFilter(GU_LINEAR,GU_LINEAR);
    sceGuTexWrap(GU_REPEAT,GU_REPEAT);
    sceGuTexScale(1,1);
    sceGuEnable(GU_FOG);
    sceGuFog(100,235,0xffedc591);
    sceGuFinish();
    sceGuSync(0,0);
    sceDisplayWaitVblankStart();
    sceGuDisplay(GU_TRUE);
}

static float axis(int v) {
    v-=128;
    return v>22 ? (v-22)/105.f : v< -22 ? (v+22)/106.f : 0;
}

int main() {
    int thread=sceKernelCreateThread("Callbacks",callbacks,0x11,4096,0,nullptr);
    if (thread>=0) sceKernelStartThread(thread,0,nullptr);
    scePowerSetClockFrequency(333,333,166);
    sceCtrlSetSamplingCycle(0);
    sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);
    const char* error=nullptr;
    if (!openWorld("world.spw")) error="world.spw";
    else if (!openTerrain("world.dwld")) error="world.dwld";
    else if (!street::open("actors.spa")) error="actors.spa";
    if (error) {
        pspDebugScreenInit();
        pspDebugScreenPrintf("SanOpendreas\nCould not load %s\nCheck game files and 64 MiB PSP mode.\nPress START to exit.",error);
        while (!quit) {
            SceCtrlData pad{};
            sceCtrlReadBufferPositive(&pad,1);
            if (pad.Buttons&PSP_CTRL_START) break;
        }
        sceKernelExitGame();
        return 1;
    }
    bool audio=sfx::start();
    graphics();
    Camera c;
    unsigned previous=0;
    bool freeView=false,paused=false,recentre=false;
    unsigned last=sceKernelGetSystemTimeLow();
    while (!quit) {
        SceCtrlData pad{};
        sceCtrlPeekBufferPositive(&pad,1);
        auto held=[&](unsigned key){return int((pad.Buttons&key)!=0);};

        unsigned now=sceKernelGetSystemTimeLow();
        float dt=fminf(.08f,(now-last)*.000001f);
        last=now;
        unsigned pressed=pad.Buttons&~previous;
        previous=pad.Buttons;
        bool l=held(PSP_CTRL_LTRIGGER),r=held(PSP_CTRL_RTRIGGER);
        if (pressed&PSP_CTRL_START) {
            if (held(PSP_CTRL_SELECT)) break;
            paused=!paused;
            sfx::pause(paused || freeView);
        }
        if (paused) {
            sceDisplayWaitVblankStart();
            continue;
        }
        bool cycle=pressed&PSP_CTRL_SELECT;
        if (cycle && l) {
            recentre=false;
            if (r) { street::reset(); freeView=false; }
            else freeView=!freeView;
            sfx::pause(freeView);
            cycle=false;
        }
        if (!freeView) {
            bool car=street::driving();
            float x=axis(pad.Lx),y=-axis(pad.Ly);
            street::Controls input{};
            input.side=l ? 0 : x;
            input.forward=car ? held(PSP_CTRL_CROSS)-held(PSP_CTRL_SQUARE) : l ? 0 : y;
            if (pressed&PSP_CTRL_LTRIGGER) recentre=true;
            if (l && (x || y || r || held(PSP_CTRL_SELECT))) recentre=false;
            input.centre=!l && recentre;
            if (!l) recentre=false;
            input.look=l;
            input.behind=l && r;
            input.turn=l && !r ? x : 0;
            input.tilt=l && !r ? y : 0;
            input.fast=!car && held(PSP_CTRL_CROSS);
            input.brake=car && r && !l;
            input.pull=car && !l ? -y : 0;
            input.hop=car && !l && (pressed&PSP_CTRL_CIRCLE);
            input.enter=pressed&PSP_CTRL_TRIANGLE;
            input.jump=!car && (pressed&PSP_CTRL_SQUARE);
            input.cycle=cycle;
            input.aim=!car && r && !l;
            input.duck=!car && !r && !l && (pressed&PSP_CTRL_DOWN);
            input.freeAim=input.aim && (pressed&PSP_CTRL_DOWN);
            input.attack=held(PSP_CTRL_CIRCLE);
            if (car && !l) {
                if (pressed&PSP_CTRL_DOWN) input.direction=street::DriveAim::Cancel;
                else if (pressed&PSP_CTRL_LEFT) input.direction=street::DriveAim::Left;
                else if (pressed&PSP_CTRL_RIGHT) input.direction=street::DriveAim::Right;
                else if (pressed&PSP_CTRL_UP) input.direction=street::DriveAim::Forward;
            }
            input.swap=car ? 0 : int(bool(pressed&PSP_CTRL_RIGHT))-int(bool(pressed&PSP_CTRL_LEFT));
            c=street::update(input,dt);
        } else {
            const float turn=held(PSP_CTRL_CIRCLE)-held(PSP_CTRL_SQUARE);
            const float tilt=held(PSP_CTRL_TRIANGLE)-held(PSP_CTRL_CROSS);
            c.yaw+=dt*2*turn;
            c.pitch=fmaxf(-1.45f,fminf(1.45f,c.pitch+dt*1.4f*tilt));
            float speed=dt*7.f;
            c.x+=speed*(axis(pad.Lx)*cosf(c.yaw)-axis(pad.Ly)*sinf(c.yaw));
            c.z+=speed*(axis(pad.Lx)*sinf(c.yaw)+axis(pad.Ly)*cosf(c.yaw));
            c.y+=speed*(held(PSP_CTRL_RTRIGGER)-held(PSP_CTRL_LTRIGGER));
        }
        sceGuStart(GU_DIRECT,list);
        sceGuClearColor(0xffedc591);
        sceGuClearDepth(0);
        sceGuClear(GU_COLOR_BUFFER_BIT|GU_DEPTH_BUFFER_BIT);
        bindTexture(nullptr,nullptr);
        sceGuTexFlush();
        sceGumMatrixMode(GU_PROJECTION);
        sceGumLoadIdentity();
        sceGumPerspective(62,480.f/272,.35f,340);
        sceGumMatrixMode(GU_VIEW);
        sceGumLoadIdentity();
        ScePspFVector3 eye{c.x,c.y,c.z},up{0,1,0};
        ScePspFVector3 target{c.x+sinf(c.yaw)*cosf(c.pitch),c.y+sinf(c.pitch),c.z-cosf(c.yaw)*cosf(c.pitch)};
        sceGumLookAt(&eye,&target,&up);
        sceGumMatrixMode(GU_MODEL);
        current=nullptr;
        drawWorld(c);
        street::draw();
        if (!freeView) combatHud(c.yaw);
        sceGuFinish();
        sceGuSync(0,0);
        sceDisplayWaitVblankStart();
        sceGuSwapBuffers();
    }
    if (audio) sfx::stop();
    sceGuTerm();
    sceKernelExitGame();
    return 0;
}
