#include "audio_stream.h"
#include <atomic>
#include <cmath>
#include <cstring>
#include <initializer_list>
#ifdef __3DS__
#include <3ds.h>
#else
#include <SDL.h>
#ifdef __vita__
#include <psp2/net/net.h>
#include <psp2/net/http.h>
#include <psp2/sysmodule.h>
#include <psp2/libssl.h>
#else
#include <unistd.h>
#include <spawn.h>
#include <poll.h>
#include <signal.h>
#include <sys/wait.h>
#include <cerrno>
extern char** environ;
#endif
#endif

// lieff/minimp3 1e6bba12c4e0a9dbe6f6df3f2b63948afd408a13 (CC0).
#define MINIMP3_ONLY_MP3
#define MINIMP3_NO_SIMD
#define MINIMP3_IMPLEMENTATION
#include "tools/portable/vendor/minimp3.h"

namespace pc_stream {
namespace {
constexpr unsigned Rate=48000,Capacity=16384;
struct Frame { int16_t l,r; };
Frame ring[Capacity];
std::atomic<unsigned> head{},tail{};
std::atomic<bool> cancel{},done{};
bool requested,enabled,finished,failed,spatial;
char pending[256],playing[256];
float location[3],radius,left,right,level=40.f/64;
#ifdef __3DS__
Thread thread;
constexpr int Channel=14;
ndspWaveBuf waves[4]{};
Frame* linear;
unsigned nextWave;
void waitSpace() { svcSleepThread(4000000); }
#else
SDL_Thread* thread;
void waitSpace() { SDL_Delay(4); }
#endif

// Only the worker touches compressed data and decoder history. Keep partial
// frames across reads and carry the fractional source position across frames.
struct Decoder {
    mp3dec_t mp3;
    int16_t samples[MINIMP3_MAX_SAMPLES_PER_FRAME];
    uint8_t bytes[16384];
    int used;
    unsigned phase;
    Frame prev;
    bool started;
    bool push(int count,int channels,int rate) {
        for (int i=0;i<count;i++) {
            Frame cur{samples[i*channels],samples[i*channels+channels-1]};
            if (!started) { prev=cur; started=true; }
            while (phase<Rate) {
                unsigned at=head.load(std::memory_order_relaxed);
                while (at-tail.load(std::memory_order_acquire)>=Capacity) {
                    if (cancel.load()) return false;
                    waitSpace();
                }
                float f=phase/float(Rate);
                ring[at%Capacity]={int16_t(prev.l+(cur.l-prev.l)*f),int16_t(prev.r+(cur.r-prev.r)*f)};
                head.store(at+1,std::memory_order_release);
                phase+=rate;
            }
            phase-=Rate;
            prev=cur;
        }
        return !cancel.load();
    }
    bool feed(const uint8_t* data,int size) {
        if (cancel.load()) return false;
        if (size) { memcpy(bytes+used,data,size); used+=size; }
        int offset=0;
        while (used-offset>=(size ? 8192 : 1)) {
            mp3dec_frame_info_t info{};
            int n=mp3dec_decode_frame(&mp3,bytes+offset,used-offset,samples,&info);
            if (!n && !size && !info.frame_bytes) break;
            if (!n && size && info.frame_bytes>=used-offset-2048) {
                offset=used-2048;
                break;
            }
            if (info.frame_bytes<=0) return false;
            offset+=info.frame_bytes;
            if (n && (info.channels<1 || info.channels>2 || info.hz<=0 || !push(n,info.channels,info.hz))) return false;
        }
        used-=offset;
        if (offset) memmove(bytes,bytes+offset,used);
        return true;
    }
} decoder;
uint8_t chunk[4096];

#ifdef __3DS__
void fetch() {
    if (R_FAILED(httpcInit(0))) return;
    httpcContext ctx{};
    if (R_SUCCEEDED(httpcOpenContext(&ctx,HTTPC_METHOD_GET,playing,1))) {
        u32 status=0,total=0;
        bool complete=false;
        if (R_SUCCEEDED(httpcBeginRequest(&ctx)) &&
            R_SUCCEEDED(httpcGetResponseStatusCodeTimeout(&ctx,&status,5000000000ULL)) && status==200) {
            while (!cancel.load()) {
                Result rc=httpcReceiveDataTimeout(&ctx,chunk,sizeof chunk,5000000000ULL);
                if (u32(rc)==HTTPC_RESULTCODE_DOWNLOADPENDING) {
                    total+=sizeof chunk;
                    if (!decoder.feed(chunk,sizeof chunk)) break;
                } else {
                    u32 received=0,length=0;
                    if (R_SUCCEEDED(rc)) {
                        complete=true;
                        if (R_SUCCEEDED(httpcGetDownloadSizeState(&ctx,&received,&length)) &&
                            received-total<=sizeof chunk) decoder.feed(chunk,received-total);
                    }
                    break;
                }
            }
        }
        if (!complete) httpcCancelConnection(&ctx);
        httpcCloseContext(&ctx);
    }
    httpcExit();
}
#elif defined(__vita__)
void fetch() {
    for (auto mod:{SCE_SYSMODULE_SSL,SCE_SYSMODULE_HTTP})
        if (sceSysmoduleIsLoaded(mod)!=0 && sceSysmoduleLoadModule(mod)<0) return;
    if (sceSslInit(256*1024)<0) return;
    if (sceHttpInit(256*1024)<0) { sceSslTerm(); return; }
    int tmpl=sceHttpCreateTemplate("SanOpendreas",SCE_HTTP_VERSION_1_1,1);
    int conn=tmpl<0 ? -1 : sceHttpCreateConnectionWithURL(tmpl,playing,0);
    int req=conn<0 ? -1 : sceHttpCreateRequestWithURL(conn,SCE_HTTP_METHOD_GET,playing,0);
    if (req>=0) {
        int status=0;
        sceHttpSetResolveTimeOut(req,3000000);
        sceHttpSetConnectTimeOut(req,5000000);
        sceHttpSetRecvTimeOut(req,5000000);
        if (sceHttpSetAutoRedirect(req,0)>=0 && sceHttpSendRequest(req,nullptr,0)>=0 &&
            sceHttpGetStatusCode(req,&status)>=0 && status==200) {
            while (!cancel.load()) {
                int n=sceHttpReadData(req,chunk,sizeof chunk);
                if (n<=0 || !decoder.feed(chunk,n)) break;
            }
        }
        sceHttpDeleteRequest(req);
    }
    if (conn>=0) sceHttpDeleteConnection(conn);
    if (tmpl>=0) sceHttpDeleteTemplate(tmpl);
    sceHttpTerm();
    sceSslTerm();
}
#else
void fetch() {
    int pipes[2];
    if (pipe(pipes)) return;
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) { ::close(pipes[0]); ::close(pipes[1]); return; }
    pid_t pid;
    // Pass the URL as a single argv element. No shell, config, proxy,
    // redirect following or glob expansion for server-provided URLs.
    const char* args[]={"curl","-q","-fsNg","--proto","=http,https","--noproxy","*",
        "--connect-timeout","5","--speed-limit","128","--speed-time","10","--",playing,nullptr};
    int error=posix_spawn_file_actions_addclose(&actions,pipes[0]) ||
        posix_spawn_file_actions_adddup2(&actions,pipes[1],STDOUT_FILENO) ||
        (pipes[1]!=STDOUT_FILENO && posix_spawn_file_actions_addclose(&actions,pipes[1])) ||
        posix_spawnp(&pid,args[0],&actions,nullptr,const_cast<char**>(args),environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipes[1]);
    if (!error) {
        pollfd fd{pipes[0],POLLIN,0};
        while (!cancel.load()) {
            int ready=poll(&fd,1,100);
            if (!ready || (ready<0 && errno==EINTR)) continue;
            if (ready<0) break;
            int n=read(fd.fd,chunk,sizeof chunk);
            if (n<=0 || !decoder.feed(chunk,n)) break;
        }
        if (cancel.load()) kill(pid,SIGTERM);
        ::close(pipes[0]);
        while (waitpid(pid,nullptr,0)<0 && errno==EINTR) {}
    } else ::close(pipes[0]);
}
#endif

void run() {
    decoder={};
    mp3dec_init(&decoder.mp3);
    fetch();
    decoder.feed(nullptr,0);
    done=true;
}
void join() {
    if (!thread) return;
#ifdef __3DS__
    threadJoin(thread,UINT64_MAX);
    threadFree(thread);
#else
    SDL_WaitThread(thread,nullptr);
#endif
    thread=nullptr;
}
unsigned consume(float* out,unsigned frames) {
    if (!enabled) return 0;
    unsigned at=tail.load(std::memory_order_relaxed);
    unsigned available=head.load(std::memory_order_acquire)-at;
    if (!finished && !at && available<4096) return 0;
    if (frames>available) frames=available;
    for (unsigned i=0;i<frames;i++) {
        auto s=ring[(at+i)%Capacity];
        out[2*i]+=s.l*(left/32768);
        out[2*i+1]+=s.r*(right/32768);
    }
    tail.store(at+frames,std::memory_order_release);
    return frames;
}
}
unsigned played() { return tail.load(); }
void mix(float* stereo,int frames) { consume(stereo,frames); }
void volume(int value) { level=value/64.f; }
void stop() {
    cancel=true;
    enabled=requested=finished=failed=false;
#ifdef __3DS__
    if (linear) {
        ndspChnWaveBufClear(Channel);
        memset(waves,0,sizeof waves);
        nextWave=0;
    }
#endif
}
void close() {
    stop();
    join();
#ifdef __3DS__
    if (linear) linearFree(linear);
    linear=nullptr;
#endif
}
void request(const char* url,bool positional,float x,float y,float z,float range) {
    stop();
    if (!url || !*url || strlen(url)>=sizeof pending) return;
    strcpy(pending,url);
    spatial=positional;
    location[0]=x; location[1]=y; location[2]=z; radius=range;
    requested=true;
}
bool update(const float eye[3],const float axis[3]) {
    if (thread && done.load()) {
        join();
        finished=true;
        failed=enabled && !decoder.started;
    }
    if (requested && !thread) {
        requested=false;
        strcpy(playing,pending);
        head=tail=0;
        cancel=done=finished=false;
#ifdef __3DS__
        if (!linear) linear=static_cast<Frame*>(linearAlloc(4096*sizeof(Frame)));
        if (linear) {
            ndspChnSetRate(Channel,Rate);
            ndspChnSetFormat(Channel,NDSP_FORMAT_STEREO_PCM16);
            thread=threadCreate([](void*) { run(); },nullptr,128*1024,0x31,-2,false);
        }
#else
        thread=SDL_CreateThreadWithStackSize([](void*) { run(); return 0; },"mp-radio",256*1024,nullptr);
#endif
        enabled=thread!=nullptr;
        failed=!enabled;
    }
    if (failed) { failed=enabled=false; return true; }
    if (!enabled) return false;
    float gain=.65f*level,pan=0;
    if (spatial) {
        float dx=location[0]-eye[0],dy=location[1]-eye[1],dz=location[2]-eye[2];
        float d=sqrtf(dx*dx+dy*dy+dz*dz);
        gain*=fmaxf(0,1-d/radius);
        if (d>.001f) pan=(dx*axis[0]+dy*axis[1]+dz*axis[2])/d;
    }
    left=gain*(1-fmaxf(0,pan));
    right=gain*(1+fminf(0,pan));
#ifdef __3DS__
    for (int i=0;i<4;i++) {
        auto& w=waves[nextWave];
        if (w.status!=NDSP_WBUF_FREE && w.status!=NDSP_WBUF_DONE) break;
        float pcm[2048]{};
        unsigned frames=consume(pcm,1024);
        if (!frames) break;
        Frame* dst=linear+1024*nextWave;
        for (unsigned j=0;j<frames;j++) dst[j]={int16_t(pcm[2*j]*32767),int16_t(pcm[2*j+1]*32767)};
        DSP_FlushDataCache(dst,frames*sizeof(Frame));
        w={}; w.data_vaddr=dst; w.nsamples=frames;
        ndspChnWaveBufAdd(Channel,&w);
        nextWave=(nextWave+1)%4;
    }
#endif
    return false;
}
}
