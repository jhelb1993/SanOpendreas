#include "src/multiplayer/stream_url.h"
#include <strings.h>
#include <cstdio>
#ifdef MP_AAC
#include "build/faad2-2.11.2/include/neaacdec.h"
#endif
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
#elif defined(__SWITCH__) || defined(__ANDROID__)
#include "handheld_http.h"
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

// Use the bundled converter decoder in push mode with fixed memory.
#define STB_VORBIS_NO_STDIO
#define STB_VORBIS_NO_PULLDATA_API
#define STB_VORBIS_NO_INTEGER_CONVERSION
#define STB_VORBIS_MAX_CHANNELS 2
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "tools/portable/vendor/stb_vorbis.c"
#pragma GCC diagnostic pop

namespace pc_stream {
namespace {
constexpr unsigned Rate=48000,Capacity=16384;
struct Frame { int16_t l,r; };
Frame ring[Capacity];
std::atomic<unsigned> head{},tail{};
std::atomic<bool> cancel{},done{};
bool buffering;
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
    unsigned phase,skip;
    Frame prev;
    bool started;
    enum Format { Detect, Mp3, WaveHeader, Pcm, Ogg, Aac } format;
    stb_vorbis* vorbis{};
    bool ogg() {
        // The only stream worker owns the arena until stop/join.
        alignas(16) static char arena[256*1024];
        int at=0;
        if (!vorbis) {
            int error=0;
            stb_vorbis_alloc pool{arena,int(sizeof arena)};
            vorbis=stb_vorbis_open_pushdata(bytes,used,&at,&error,&pool);
            if (!vorbis) return error==VORBIS_need_more_data;
            auto info=stb_vorbis_get_info(vorbis);
            hz=info.sample_rate;
            if (hz<8000 || hz>96000) return false;
        }
        while (at<used) {
            float** pcm=nullptr;
            int count=0,ch=0;
            int n=stb_vorbis_decode_frame_pushdata(vorbis,bytes+at,used-at,&ch,&pcm,&count);
            if (n<=0) break;
            at+=n;
            if (!count) continue;
            if ((ch!=1 && ch!=2) || !pcm) return false;
            for (int base=0;base<count;) {
                int frames=count-base;
                if (frames>MINIMP3_MAX_SAMPLES_PER_FRAME/ch) frames=MINIMP3_MAX_SAMPLES_PER_FRAME/ch;
                for (int j=0;j<frames;j++) for (int c=0;c<ch;c++)
                    samples[j*ch+c]=int16_t(fmaxf(-32768,fminf(32767,pcm[c][base+j]*32768)));
                if (!push(frames,ch,hz)) return false;
                base+=frames;
            }
        }
        used-=at;
        memmove(bytes,bytes+at,used);
        return true;
    }
    unsigned channels{},hz{},width{},remaining{};
    static unsigned le(const uint8_t* p) {
        return p[0]|unsigned(p[1])<<8|unsigned(p[2])<<16|unsigned(p[3])<<24;
    }
    // Bound RIFF metadata to the existing decoder buffer. Never allocate
    // storage using a radio server's chunk size.
    bool wave() {
        if (format==WaveHeader) {
            for (unsigned at=12;;) {
                if (at+8>sizeof bytes) return false;
                if (at+8>unsigned(used)) return true;
                auto* tag=bytes+at;
                unsigned n=le(tag+4);
                at+=8;
                if (!memcmp(tag,"data",4)) {
                    if (!width || !n) return false;
                    remaining=n;
                    format=Pcm;
                    used-=at;
                    memmove(bytes,bytes+at,used);
                    break;
                }
                if (n>sizeof bytes-at) return false;
                if (n>unsigned(used)-at) return true;
                if (!memcmp(tag,"fmt ",4)) {
                    if (n<16 || (le(bytes+at)&65535)!=1) return false;
                    channels=le(bytes+at)>>16;
                    hz=le(bytes+at+4);
                    unsigned info=le(bytes+at+12),bits=info>>16;
                    if ((channels!=1 && channels!=2) || hz<8000 || hz>96000 ||
                        (bits!=8 && bits!=16) || (info&65535)!=channels*bits/8) return false;
                    width=bits/8;
                }
                at+=n+(n&1);
            }
        }
        const unsigned step=width*channels;
        unsigned consumed=0;
        while (remaining>=step && unsigned(used)-consumed>=step) {
            unsigned frames=(unsigned(used)-consumed)/step;
            if (frames>remaining/step) frames=remaining/step;
            if (frames>MINIMP3_MAX_SAMPLES_PER_FRAME/channels)
                frames=MINIMP3_MAX_SAMPLES_PER_FRAME/channels;
            for (unsigned i=0;i<frames*channels;i++) {
                auto* p=bytes+consumed+i*width;
                samples[i]=width==1 ? int16_t((int(*p)-128)*256) : int16_t(p[0]|p[1]<<8);
            }
            if (!push(frames,channels,hz)) return false;
            consumed+=frames*step;
            remaining-=frames*step;
        }
        used-=consumed;
        if (used) memmove(bytes,bytes+consumed,used);
        return remaining>=step;
    }
    bool push(int count,int channels,int rate,const int16_t* pcm=nullptr) {
        if (!pcm) pcm=samples;
        for (int i=0;i<count;i++) {
            Frame cur{pcm[i*channels],pcm[i*channels+channels-1]};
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
    bool adts() {
#ifdef MP_AAC
        while (used>=7) {
            if (bytes[0]!=255 || (bytes[1]&0xf6)!=0xf0) return false;
            int len=((bytes[3]&3)<<11)|(bytes[4]<<3)|(bytes[5]>>5);
            if (len<8) return false;
            if (len>used) break;
            if (!aac) {
                unsigned long rate=0;
                unsigned char ch=0;
                aac=NeAACDecOpen();
                if (!aac || NeAACDecInit(aac,bytes,len,&rate,&ch)!=0 || !ch || ch>2) return false;
            }
            NeAACDecFrameInfo info{};
            auto pcm=static_cast<int16_t*>(NeAACDecDecode(aac,&info,bytes,len));
            if (info.error || (info.samples && (!pcm || !info.channels || info.channels>2 ||
                info.samplerate<8000 || info.samplerate>96000 ||
                !push(info.samples/info.channels,info.channels,info.samplerate,pcm)))) return false;
            used-=len;
            memmove(bytes,bytes+len,used);
        }
        return true;
#else
        return false;
#endif
    }
#ifdef MP_AAC
    NeAACDecHandle aac{};
#endif
    void release() {
        if (vorbis) stb_vorbis_close(vorbis);
        vorbis=nullptr;
#ifdef MP_AAC
        if (aac) NeAACDecClose(aac);
        aac=nullptr;
#endif
    }
    bool feed(const uint8_t* data,int size) {
        if (cancel.load()) return false;
        if (size && skip) {
            unsigned n=unsigned(size)<skip ? unsigned(size) : skip;
            data+=n;
            size-=n;
            skip-=n;
            if (!size) return true;
        }
        if (unsigned(size)>sizeof bytes-unsigned(used)) return false;
        if (size) { memcpy(bytes+used,data,size); used+=size; }
        if (format==Detect) {
            // Packed HLS audio may start with an ID3 timestamp.
            while (used>=10 && !memcmp(bytes,"ID3",3)) {
                unsigned tag=0;
                for (int i=6;i<10;i++) {
                    if (bytes[i]&128) return false;
                    tag=(tag<<7)|bytes[i];
                }
                tag+=10;
                if (tag>1024*1024) return false;
                if (tag>unsigned(used)) {
                    skip=tag-used;
                    used=0;
                    return true;
                }
                used-=tag;
                memmove(bytes,bytes+tag,used);
            }
            if (used<12) return size!=0;
            format=!memcmp(bytes,"OggS",4) ? Ogg : !memcmp(bytes,"RIFF",4) && !memcmp(bytes+8,"WAVE",4) ? WaveHeader :
                bytes[0]==255 && (bytes[1]&0xf6)==0xf0 ? Aac : Mp3;
        }
        if (format==Aac) return adts();
        if (format==Ogg) return size && ogg();
        if (format!=Mp3) return wave();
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
std::atomic<bool> waiting{};
char destination[112];
#include "radio_http.inc"

#ifdef __3DS__
bool fetch(const char* url,Response& response) {
    if (R_FAILED(httpcInit(0))) return false;
    bool complete=false;
    httpcContext ctx{};
    if (R_SUCCEEDED(httpcOpenContext(&ctx,HTTPC_METHOD_GET,url,1))) {
        u32 status=0,total=0;

        if (R_SUCCEEDED(httpcBeginRequest(&ctx)) &&
            R_SUCCEEDED(httpcGetResponseStatusCodeTimeout(&ctx,&status,5000000000ULL))) {
            response.status=status;
            if (R_FAILED(httpcGetResponseHeader(&ctx,"Location",response.location,sizeof response.location)) ||
                response.location[255]) response.location[0]=0;
            char type[128]{};
            if (R_SUCCEEDED(httpcGetResponseHeader(&ctx,"Content-Type",type,sizeof type))) {
                type[127]=0;
                response.playlist|=strstr(type,"mpegurl") || strstr(type,"scpls");
            }
            if (status==200) while (!cancel.load()) {
                Result rc=httpcReceiveDataTimeout(&ctx,chunk,sizeof chunk,5000000000ULL);
                if (u32(rc)==HTTPC_RESULTCODE_DOWNLOADPENDING) {
                    total+=sizeof chunk;
                    if (!response.feed(sizeof chunk)) break;
                } else {
                    u32 received=0,length=0;
                    if (R_SUCCEEDED(rc)) {
                        complete=true;
                        if (R_SUCCEEDED(httpcGetDownloadSizeState(&ctx,&received,&length)) &&
                            received-total<=sizeof chunk) response.feed(received-total);
                    }
                    break;
                }
            }
        }
        if (!complete) httpcCancelConnection(&ctx);
        httpcCloseContext(&ctx);
    }
    httpcExit();
    return complete;
}
#elif defined(__vita__)
bool fetch(const char* url,Response& response) {
    for (auto mod:{SCE_SYSMODULE_SSL,SCE_SYSMODULE_HTTP})
        if (sceSysmoduleIsLoaded(mod)!=0 && sceSysmoduleLoadModule(mod)<0) return false;
    if (sceSslInit(256*1024)<0) return false;
    if (sceHttpInit(256*1024)<0) { sceSslTerm(); return false; }
    bool complete=false;
    int tmpl=sceHttpCreateTemplate("SanOpendreas",SCE_HTTP_VERSION_1_1,1);
    int conn=tmpl<0 ? -1 : sceHttpCreateConnectionWithURL(tmpl,url,0);
    int req=conn<0 ? -1 : sceHttpCreateRequestWithURL(conn,SCE_HTTP_METHOD_GET,url,0);
    if (req>=0) {
        int status=0;
        sceHttpSetResolveTimeOut(req,3000000);
        sceHttpSetConnectTimeOut(req,5000000);
        sceHttpSetRecvTimeOut(req,5000000);
        if (sceHttpSetAutoRedirect(req,0)>=0 && sceHttpSendRequest(req,nullptr,0)>=0 &&
            sceHttpGetStatusCode(req,&status)>=0) {
            response.status=status;
            char* headers=nullptr;
            unsigned length=0;
            if (sceHttpGetAllResponseHeaders(req,&headers,&length)>=0 && headers) {
                while (length) {
                    auto e=static_cast<char*>(memchr(headers,'\n',length));
                    unsigned n=e ? unsigned(e-headers) : length;
                    response.header(headers,n);
                    if (!e) break;
                    headers=e+1;
                    length-=n+1;
                }
            }
            if (status==200) while (!cancel.load()) {
                int n=sceHttpReadData(req,chunk,sizeof chunk);
                if (n<=0) { complete=n==0; break; }
                if (!response.feed(n)) break;
            }
        }
        sceHttpDeleteRequest(req);
    }
    if (conn>=0) sceHttpDeleteConnection(conn);
    if (tmpl>=0) sceHttpDeleteTemplate(tmpl);
    sceHttpTerm();
    sceSslTerm();
    return complete;
}
#elif defined(__SWITCH__) || defined(__ANDROID__)
bool fetch(const char* url,Response& response) {
    return mp::handheld::get(url,response,[&](const unsigned char* bytes,unsigned n) {
        if (response.invalid || n>sizeof chunk) return false;
        memcpy(chunk,bytes,n);
        return response.feed(n);
    },[]{ return cancel.load(); });
}
#else
bool fetch(const char* url,Response& response) {
    int pipes[2];
    if (pipe(pipes)) return false;
    posix_spawn_file_actions_t actions;
    if (posix_spawn_file_actions_init(&actions)) { ::close(pipes[0]); ::close(pipes[1]); return false; }
    pid_t pid;
    // Pass the URL as a single argv element. No shell, config, proxy,
    // redirect following or glob expansion for server-provided URLs.
    const char* args[]={"curl","-q","-isNg","--proto","=http,https","--noproxy","*",
        "--connect-timeout","5","--speed-limit","128","--speed-time","10","--",url,nullptr};
    int error=posix_spawn_file_actions_addclose(&actions,pipes[0]) ||
        posix_spawn_file_actions_adddup2(&actions,pipes[1],STDOUT_FILENO) ||
        (pipes[1]!=STDOUT_FILENO && posix_spawn_file_actions_addclose(&actions,pipes[1])) ||
        posix_spawnp(&pid,args[0],&actions,nullptr,const_cast<char**>(args),environ);
    posix_spawn_file_actions_destroy(&actions);
    ::close(pipes[1]);
    if (!error) {
        pollfd fd{pipes[0],POLLIN,0};
        char line[8192];
        unsigned used=0,headerBytes=0;
        bool body=false,eof=false;
        while (!cancel.load()) {
            int ready=poll(&fd,1,100);
            if (!ready || (ready<0 && errno==EINTR)) continue;
            if (ready<0) break;
            int n=read(fd.fd,chunk,sizeof chunk);
            if (n<=0) { eof=n==0; break; }
            int at=0;
            while (!body && at<n && !response.invalid) {
                char c=chunk[at++];
                if (!c || ++headerBytes>32768 || used>=sizeof line-1) { response.invalid=true; break; }
                if (c!='\n') { line[used++]=c; continue; }
                if (used && line[used-1]=='\r') --used;
                line[used]=0;
                if (!response.status) {
                    if (sscanf(line,"HTTP/%*s %3u",&response.status)!=1) response.invalid=true;
                } else if (!used) {
                    if (response.status/100==1) response.status=0;
                    else body=true;
                } else if (response.status>=200) response.header(line,used);
                used=0;
            }
            if (response.invalid || (body && response.status!=200)) break;
            if (body && at<n) {
                memmove(chunk,chunk+at,n-at);
                if (!response.feed(n-at)) break;
            }
        }
        if (!eof) kill(pid,SIGTERM);
        ::close(pipes[0]);
        int status=0;
        while (waitpid(pid,&status,0)<0 && errno==EINTR) {}
        return body && eof && WIFEXITED(status) && WEXITSTATUS(status)==0;
    } else ::close(pipes[0]);
    return false;
}
#endif

void resetDecoder() {
    decoder.release();
    decoder={};
    mp3dec_init(&decoder.mp3);
}
void pauseMs(unsigned ms) {
    for (unsigned i=0;i<ms && !cancel;i+=4) waitSpace();
}

bool download(Url& url,Response& r,bool segment) {
    unsigned retries=0,redirects=0;
    while (authorize(url)) {
        r={};
        r.segment=segment;
        r.pid=-2;
        size_t end=strcspn(url,"?#");
        r.playlist=!segment && end>=5 && (!strncasecmp(url+end-4,".m3u",4) ||
            !strncasecmp(url+end-5,".m3u8",5) || !strncasecmp(url+end-4,".pls",4));
        bool complete=fetch(url,r);
        if (cancel || r.invalid) return false;
        if (r.status==301 || r.status==302 || r.status==303 || r.status==307 || r.status==308) {
            Url next;
            if (++redirects>5 || !resolve(url,r.location,next) || !strcmp(next,url)) return false;
            strcpy(url,next);
            continue;
        }
        if (r.status==200 && (complete || (decoder.format==Decoder::Pcm && !decoder.remaining)))
            return !r.fill;
        if ((r.status && r.status!=200 && r.status!=408 && r.status!=429 && r.status<500) ||
            retries>=3 || (segment && (r.audio || r.pid!=-2))) return false;
        if (r.audio) resetDecoder();
        pauseMs(250u<<retries++);
    }
    return false;
}

// Bounded master -> media -> segment traversal. A station list selects
// the first URL. HLS follows media sequence numbers across live refreshes.
Response levels[4];
bool play(Url& url,unsigned depth,bool segment) {
    if (depth>=4) return false;
    auto& r=levels[depth];
    uint64_t next=0;
    while (download(url,r,segment)) {
        if (!r.playlist || segment) return true;
        if (memchr(r.text,0,r.size)) return false;
        bool ended=strstr(r.text,"#EXT-X-ENDLIST")!=nullptr;
        bool pls=!strncasecmp(r.text,"[playlist]",10);
        bool media=strstr(r.text,"#EXT-X-TARGETDURATION:") || strstr(r.text,"#EXT-X-MEDIA-SEQUENCE:");
        if (strstr(r.text,"#EXT-X-KEY:") || strstr(r.text,"#EXT-X-MAP:") ||
            strstr(r.text,"#EXT-X-BYTERANGE:")) return false;
        uint64_t seq=0;
        unsigned delay=1000;
        bool listed=false;
        char* save=nullptr;
        for (auto line=strtok_r(r.text,"\r\n",&save);line && !cancel;line=strtok_r(nullptr,"\r\n",&save)) {
            if (!strncmp(line,"#EXT-X-MEDIA-SEQUENCE:",22)) seq=strtoull(line+22,nullptr,10);
            if (!strncmp(line,"#EXT-X-TARGETDURATION:",22)) {
                auto seconds=strtoul(line+22,nullptr,10);
                if (seconds && seconds<=20) delay=seconds*500;
            }
            if (*line=='#') continue;
            if (pls) {
                if (strncasecmp(line,"File1=",6)) continue;
                line+=6;
            }
            listed=true;
            if (media && seq++<next) continue;
            Url child;
            if (!resolve(url,line,child) || !strcmp(child,url)) return false;
            if (!media) return play(child,depth+1,false);
            if (!play(child,depth+1,true)) return false;
            next=seq;
        }
        if (cancel || !media || !listed) return false;
        // strtok_r replaced the line endings. ENDLIST was recorded before parsing.
        if (ended) return true;
        pauseMs(delay);
    }
    return false;
}
void run() {
    resetDecoder();
    Url url;
    strcpy(url,playing);
    if (mp::streamOrigin(url,approved) && play(url,0,false)) decoder.feed(nullptr,0);
    decoder.release();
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
    if (!finished && buffering && available<6144) return 0;
    buffering=available<=frames;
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
const char* pendingOrigin() {
    return !cancel && waiting ? destination : nullptr;
}
bool approve(const char* url,const char* origin) {
    if (!pendingOrigin() || strcmp(playing,url) || strcmp(destination,origin)) return false;
    waiting=false;
    return true;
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
        buffering=true;
        waiting=false;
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
