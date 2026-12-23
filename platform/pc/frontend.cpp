#include "platform/pc/checkpoints.h"
// Boot sequence shared by SDL, vitaGL and the 3DS immediate-mode renderer.
#include "platform/pc/frontend.h"
#include "platform/pc/multiplayer.h"
#include "tools/portable/gamefiles.h"
#include "mem/mem.h"
#include "platform/pc/scm.h"
#include "game/scm_vm.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <strings.h>
#include <cmath>
#include <GL/gl.h>
extern "C" {
#include "tools/portable/txd.h"
}
#include "tools/portable/vendor/pl_mpeg.h"
#ifdef __3DS__
#include <3ds.h>
#else
#include "platform/pc/sdl_output.h"
#endif

bool pc_menu_font(gamefiles& files);
float pc_text_width(const char*,float,unsigned limit=~0u);
void pc_menu_text(const char*,float,float,float,unsigned);

namespace {
enum Screen { Movie, Title, Main, Modes, Servers, Load };
Screen screen;
unsigned cursor;
// The boot script borrows the gameplay VM until PCDRIVE opens its buffer.
// Keep this host independent of player, collision and world initialization.
struct MenuHost final : scm::Host {
    unsigned keys=0;
    void* allocBytes(size_t bytes) override { return mem::alloc(bytes,mem::TAG_TEMP); }
    void freeBytes(void* p) override { mem::free(p); }
    bool isButtonPressed(int,int id) override { return id==16 && (keys&FRONT_OK); }
    void readSticks(int,int32_t&,int32_t& y,int32_t&,int32_t&) override {
        y=keys&FRONT_UP ? -128 : keys&FRONT_DOWN ? 127 : 0;
    }
} menuHost;

constexpr uint8_t I=scm::PARAM_INT8,G=scm::PARAM_GLOBAL_VAR;
struct Label {
    uint8_t kind=scm::PARAM_SHORT_STR;
    char text[8]{};
    constexpr Label(const char* name="") {
        for (unsigned n=0;n<8 && name[n];++n) text[n]=name[n];
    }
};
struct MenuProgram {
    // Globals 0, 4 and 8 hold handle, highlighted row and accepted row.
    uint8_t create[30]={0xd4,8,scm::PARAM_SHORT_STR,'F','R','O','N','T',0,0,0,
                        I,0,I,0,I,0,I,1,I,1,I,1,I,0,G,0,0,0x4e,0};
    uint8_t column[7]={0xdb,8,G,0,0,I,0};
    Label labels[1+scm::ScriptMenu::Rows];
    uint8_t first[9]={0x0e,9,G,0,0,I,0,0x4e,0};
    uint8_t quit[9]={0x0e,9,G,0,0,I,3,0x4e,0};
    uint8_t query[18]={0xd7,8,G,0,0,G,4,0,0xd8,8,G,0,0,G,8,0,0x4e,0};
    uint8_t remove[7]={0xda,8,G,0,0,0x4e,0};
};
constexpr MenuProgram mainPage=[] {
    MenuProgram page{};
    page.labels[1]="START";
    page.labels[2]="SAMP";
    page.labels[3]="LOAD";
    page.labels[4]="QUIT";
    return page;
}();
constexpr MenuProgram modePage=[] {
    auto page=mainPage;
    page.labels[1]="STORY";
    page.labels[2]="YOLO";
    page.labels[3]="BACK";
    page.labels[4]="";
    return page;
}();
bool menuActive;
bool command(unsigned offset,unsigned keys=0) {
    auto& vm=pc_scm::runtime();
    int id=vm.startThread(offset,offset,"PCMENU");
    if (id<0) return false;
    menuHost.keys=keys;
    vm.update(0);
    menuHost.keys=0;
    return !vm.thread(id)->faulted && !vm.thread(id)->active;
}
void closeMenu() {
    if (!menuActive) return;
    auto& vm=pc_scm::runtime();
    command(offsetof(MenuProgram,remove));
    vm.shutdown();
    vm.setHost(nullptr);
    menuActive=false;
}
bool openMenu(Screen next) {
    closeMenu();
    auto& vm=pc_scm::runtime();
    vm.setHost(&menuHost);
    const auto& page=next==Main ? mainPage : modePage;
    menuActive=vm.openBuffer(reinterpret_cast<const uint8_t*>(&page),sizeof page,64);
    if (!menuActive || !command(0) || !command(offsetof(MenuProgram,column)) || !vm.activePanel()) {
        vm.shutdown();
        vm.setHost(nullptr);
        menuActive=false;
        return false;
    }
    screen=next;
    cursor=0;
    return true;
}
const char* caption(const char* key) {
    if (!strcmp(key,"START")) return "START GAME";
    if (!strcmp(key,"SAMP")) return "open.mp";
    if (!strcmp(key,"LOAD")) return "LOAD GAME";
    if (!strcmp(key,"QUIT")) return "QUIT GAME";
    if (!strcmp(key,"STORY")) return "STORY MODE";
    if (!strcmp(key,"YOLO")) return "YOLO MODE";
    return "BACK";
}

float elapsed;
gamefiles files;
plm_t* movie;
GLuint art;
uint8_t* pixels;
int videoW,videoH;
bool dirty;

#ifdef __3DS__
constexpr unsigned Blocks=10;
ndspWaveBuf waves[Blocks];
int16_t* samples;
unsigned nextBlock;
bool startSound(int rate) {
    if (R_FAILED(ndspInit())) return false;
    samples=(int16_t*)linearAlloc(Blocks*PLM_AUDIO_SAMPLES_PER_FRAME*2*sizeof(int16_t));
    if (!samples) { ndspExit(); return false; }
    nextBlock=0;
    memset(waves,0,sizeof waves);
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    ndspChnReset(0);
    ndspChnSetFormat(0,NDSP_FORMAT_STEREO_PCM16);
    ndspChnSetRate(0,rate);
    return true;
}
void soundFrame(plm_t*,plm_samples_t* sound,void*) {
    auto& wave=waves[nextBlock];
    if (wave.status==NDSP_WBUF_PLAYING || wave.status==NDSP_WBUF_QUEUED) return;
    auto* dst=samples+nextBlock*2*PLM_AUDIO_SAMPLES_PER_FRAME;
    for (unsigned j=0;j<2*sound->count;++j)
        dst[j]=int16_t(22000*fmaxf(-1,fminf(1,sound->interleaved[j])));
    DSP_FlushDataCache(dst,sound->count*4);
    wave={};
    wave.data_pcm16=dst;
    wave.nsamples=sound->count;
    ndspChnWaveBufAdd(0,&wave);
    nextBlock=(nextBlock+1)%Blocks;
}
void stopSound() {
    if (!samples) return;
    ndspChnWaveBufClear(0);
    ndspExit();
    linearFree(samples);
    samples=nullptr;
}
#else
PcAudioOutput device;
bool startSound(int rate) {
    SDL_AudioSpec spec{};
    spec.freq=rate;
    spec.format=AUDIO_F32SYS;
    spec.channels=2;
    spec.samples=1024;
    if (!device.open(spec)) return false;
    device.pause(false);
    return true;
}
void soundFrame(plm_t*,plm_samples_t* sound,void*) {
    device.push(sound->interleaved,2*sound->count*sizeof(float));
}
void stopSound() {
    device.close();
}
#endif

void videoFrame(plm_t*,plm_frame_t* frame,void*) {
    if (int(frame->width)!=videoW || int(frame->height)!=videoH) return;
    plm_frame_to_rgba(frame,pixels,videoW*4);
    dirty=true;
}
void stopMovie() {
    stopSound();
    if (movie) plm_destroy(movie);
    movie=nullptr;
    mem::free(pixels);
    pixels=nullptr;
    dirty=false;
}
void releaseArt() {
    if (art) glDeleteTextures(1,&art);
    art=0;
}
void upload(int w,int h,const uint8_t* rgba) {
    if (!art) {
        glGenTextures(1,&art);
        glBindTexture(GL_TEXTURE_2D,art);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
#ifdef __3DS__
        constexpr int internal=GL_FRONTEND_RGBA;
#else
        constexpr int internal=GL_RGBA;
#endif
        glTexImage2D(GL_TEXTURE_2D,0,internal,w,h,0,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    } else {
        glBindTexture(GL_TEXTURE_2D,art);
        glTexSubImage2D(GL_TEXTURE_2D,0,0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,rgba);
    }
}
void loadArt(const char* path,const char* name) {
    releaseArt();
    uint8_t* data=nullptr;
    size_t length=0;
    if (!gamefiles_read_file(&files,path,&data,&length)) return;
    txd_texture t{};
    for (unsigned i=0;txd_get(data,length,i,&t);++i) {
        if (strcasecmp(t.name,name)) continue;
        uint8_t* image=nullptr;
        uint16_t w,h;
        if (txd_decode(&t,0,&image,&w,&h)) {
            upload(w,h,image);
            free(image);
        }
        break;
    }
    free(data);
}
void enter(Screen next) {
    screen=next;
    elapsed=0;
    cursor=0;
    if (next==Title) {
        stopMovie();
        loadArt("models/txd/LOADSCS.txd","title_pc_US");
    } else if (next==Main) {
        if (!pc_menu_font(files) || !openMenu(Main)) return;
        loadArt("models/fronten2.txd","back8");
    }
}
void rectangle(float x,float y,float w,float h,unsigned rgb) {
    glDisable(GL_TEXTURE_2D);
    glColor4ub(rgb>>16,rgb>>8,rgb,255);
    glRectf(x,y,x+w,y+h);
}
void picture(float x,float y,float w,float h) {
    if (!art) return;
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D,art);
    glColor4ub(255,255,255,255);
    glBegin(GL_QUADS);
    glTexCoord2f(0,0); glVertex2f(x,y);
    glTexCoord2f(1,0); glVertex2f(x+w,y);
    glTexCoord2f(1,1); glVertex2f(x+w,y+h);
    glTexCoord2f(0,1); glVertex2f(x,y+h);
    glEnd();
}
void draw(float width,const char* loading=nullptr,int stage=0,int stages=1) {
    glPushAttrib(GL_ENABLE_BIT|GL_COLOR_BUFFER_BIT|GL_CURRENT_BIT|GL_TEXTURE_BIT|GL_TRANSFORM_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glOrtho(0,width,540,0,-1,1);
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    rectangle(0,0,width,540,0);
    if (loading) {
        float x=width*.5f-170;
        rectangle(x,275,340,5,0x182531);
        rectangle(x,275,340.f*stage/stages,5,0xffc670);
        pc_menu_text(loading,x,233,20,0xd1e2f2);
    } else if (screen==Movie || screen==Title) {
        if (dirty) {
            upload(videoW,videoH,pixels);
            dirty=false;
        }
        float w=fminf(width,720);
        picture((width-w)/2,270-w*.375f,w,w*.75f);
    } else if (screen==Servers) {
        mp_draw(width,540);
    } else if (screen==Load) {
        checkpoints::draw(width);
    } else {
        const auto& column=pc_scm::runtime().activePanel()->columns[0];
        float w=fminf(width,1080);
        picture((width-w)/2,0,w,410);
        float x=width*.5f-170;
        for (unsigned i=0;i<scm::ScriptMenu::Rows && *column.cells[i].key;++i) {
            const char* row=caption(column.cells[i].key);
            float y=(screen==Main ? 258 : 312)+i*54;
            bool selected=cursor==i;
            if (selected) {
                rectangle(x,y,340,48,0x182531);
                rectangle(x,y,5,48,0xffc670);
            }
            float left=width*.5f-pc_text_width(row,20)*.5f;
            pc_menu_text(row,left+2,y+10,20,0);
            pc_menu_text(row,left,y+8,20,selected ? 0xffc670 : 0xd1e2f2);
        }
#ifdef __ANDROID__
        const char* help="TAP TO SELECT";
#elif defined(__3DS__) || defined(PC_PORTMASTER)
        const char* help="A SELECT    B BACK";
#elif defined(__vita__)
        const char* help="CROSS SELECT    CIRCLE BACK";
#else
        const char* help="ENTER SELECT    ESC BACK";
#endif
        pc_menu_text(help,width*.5f-pc_text_width(help,10)*.5f,502,10,0x94a6b8);
    }
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glPopAttrib();
}
}

#ifdef __ANDROID__
extern "C" unsigned touch_front(float x,float y) {
    if (screen==Movie || screen==Title) return FRONT_OK;
    if (screen==Load) {
        if (fabsf(x)>250 || y<94 || y>=445) return FRONT_BACK;
        checkpoints::touch(unsigned((y-94)/39));
        return FRONT_OK;
    }
    const int top=screen==Main ? 258 : 312;
    if (!menuActive || screen==Servers || fabsf(x)>170 || y<top || y>=474) return 0;
    const unsigned target=unsigned((y-top)/54);
    for (int n=0;target!=cursor && n<4;n++) {
        auto& vm=pc_scm::runtime();
        vm.update(0);
        if (!command(offsetof(MenuProgram,query),FRONT_DOWN)
            || !command(offsetof(MenuProgram,query))) return 0;
        cursor=vm.globalInt(4);
    }
    return cursor==target ? FRONT_OK : 0;
}
#endif

extern "C" void pc_front_open(const char* root) {
    pc_scm::requestCampaign(false);
#ifdef __3DS__
    checkpoints::directory("sdmc:/3ds/sanopendreas");
#elif defined(__vita__)
    checkpoints::directory("ux0:data/sanopendreas");
#elif defined(__SWITCH__)
    checkpoints::directory("sdmc:/switch/sanopendreas");
#else
    char* folder=SDL_GetPrefPath(nullptr,"sanopendreas");
    checkpoints::directory(folder);
    SDL_free(folder);
#endif
    if (!gamefiles_init(&files,root)) { screen=Main; return; }
    char path[PATH_MAX];
    if (gamefiles_resolve(&files,"movies/Logo.mpg",path))
        movie=plm_create_with_filename(path);
    if (movie && plm_has_headers(movie)) {
        videoW=plm_get_width(movie);
        videoH=plm_get_height(movie);
        if (videoW>0 && videoH>0 && videoW<=1024 && videoH<=768 && !(videoW%2 || videoH%2))
            pixels=(uint8_t*)mem::alloc(videoW*videoH*4,mem::TAG_TEMP);
    }
    if (!pixels) { enter(Title); return; }
    memset(pixels,255,videoW*videoH*4);
    plm_set_video_decode_callback(movie,videoFrame,nullptr);
    int rate=plm_get_samplerate(movie);
    if (rate>0 && startSound(rate)) {
        plm_set_audio_lead_time(movie,.08);
        plm_set_audio_decode_callback(movie,soundFrame,nullptr);
    } else plm_set_audio_enabled(movie,0);
    enter(Movie);
}

extern "C" int pc_front_frame(unsigned keys,float dt,int width,int height) {
    if (screen>=Main && !menuActive) return FRONT_GAME;
    if (screen==Load) {
        if (keys&FRONT_BACK) screen=Main;
        else if (checkpoints::input(keys)) return FRONT_GAME;
        if (width>0 && height>0) draw(540.f*width/height);
        return FRONT_WAIT;
    }
    dt=fminf(.12f,fmaxf(0,dt));
    elapsed+=dt;
    if (screen==Movie) {
        if (!(keys&(FRONT_OK|FRONT_BACK))) plm_decode(movie,dt);
        if ((keys&(FRONT_OK|FRONT_BACK)) || plm_has_ended(movie) || elapsed>30) enter(Title);
    } else if (screen==Title) {
        if (elapsed>=2 || !art || (keys&(FRONT_OK|FRONT_BACK))) enter(Main);
    } else if (screen==Servers) {
        unsigned now=unsigned(elapsed*1000);
        if (keys&FRONT_BACK) mp_keypress(MP_BACK,now);
        else if (keys&FRONT_OK) mp_keypress(MP_ACCEPT,now);
        else if (keys&FRONT_UP) mp_keypress(MP_UP,now);
        else if (keys&FRONT_DOWN) mp_keypress(MP_DOWN,now);
        else if (keys&FRONT_LEFT) mp_keypress(MP_LEFT,now);
        else if (keys&FRONT_RIGHT) mp_keypress(MP_RIGHT,now);
        else if (keys&FRONT_DELETE) mp_keypress(MP_DELETE,now);
        if (!mp_visible()) screen=Main;
        else if (mp_boot_frame(now)) return FRONT_MP;
    } else {
        auto& vm=pc_scm::runtime();
        if (keys&FRONT_BACK) {
            if (screen==Modes) {
                if (!openMenu(Main)) return FRONT_QUIT;
            } else if (!command(offsetof(MenuProgram,quit))) return FRONT_QUIT;
        } else if (keys) {
            // Inputs are already edges. Release the previous VM pad state.
            vm.update(0);
            if (!command(offsetof(MenuProgram,query),keys)) return FRONT_QUIT;
            const int row=vm.globalInt(8);
            if (row>=0) {
                if (screen==Main && row==3) return FRONT_QUIT;
                if (screen==Main && row==2) {
                    checkpoints::browse(false);
                    screen=Load;
                    return FRONT_WAIT;
                }
                if (screen==Main && row==1) {
#ifdef __3DS__
                    mp_boot_open("sdmc:/3ds/sanopendreas/multiplayer.cfg");
#elif defined(__vita__)
                    mp_boot_open("ux0:data/sanopendreas/multiplayer.cfg");
#elif defined(__SWITCH__)
                    mp_boot_open("sdmc:/switch/sanopendreas/multiplayer.cfg");
#else
                    char* dir=SDL_GetPrefPath(NULL, "sanopendreas");
                    char path[4096];
                    int n=snprintf(path,sizeof path,"%smultiplayer.cfg",dir ? dir : "");
                    mp_boot_open(dir && n>0 && n<int(sizeof path) ? path : nullptr);
                    SDL_free(dir);
#endif
                    screen=Servers;
                } else {
                    if (screen==Modes && row!=2) {
                        pc_scm::requestCampaign(row==0);
                        return row ? FRONT_YOLO : FRONT_GAME;
                    }
                    if (!openMenu(screen==Main ? Modes : Main)) return FRONT_QUIT;
                }
            }
        }
        if (keys) {
            if (!command(offsetof(MenuProgram,query))) return FRONT_QUIT;
            cursor=vm.globalInt(4);
        }
    }
    if (screen>=Main && !menuActive) return FRONT_GAME;
    if (width>0 && height>0) draw(540.f*width/height);
    return FRONT_WAIT;
}
extern "C" void pc_front_loading(int w,int h,const char* label,int stage,int stages) {
    if (w>0 && h>0) draw(540.f*w/h,label,stage,stages);
}
extern "C" void pc_front_close() {
    closeMenu();
    stopMovie();
    releaseArt();
}
