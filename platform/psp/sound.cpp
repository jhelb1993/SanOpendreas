#include "sound.h"
#include <atomic>
#include <cmath>
#include <cstring>
#ifdef __PSP__
#include <pspkernel.h>
#include <pspaudio.h>
#endif

namespace sfx {
namespace {
constexpr unsigned Block=512, Queue=64, Shots=10;
const Sample* samples;
const unsigned char* data;
struct Command { Sound sound; unsigned step; int left,right,loop; };
struct Voice {
    const int16_t* pcm;
    Command cmd;
    unsigned length,pos,frac;
};
Command queue[Queue];
Voice voices[Loops+Shots];
unsigned nextShot;
std::atomic<unsigned> head{0},tail{0},paused{0};
static_assert(std::atomic<unsigned>::is_always_lock_free);

void send(Command cmd) {
    unsigned i=head.load(std::memory_order_relaxed);
    unsigned next=(i+1)%Queue;
    if (next==tail.load(std::memory_order_acquire)) {
        return;
    }
    queue[i]=cmd;
    head.store(next,std::memory_order_release);
}
void consume() {
    unsigned i=tail.load(std::memory_order_relaxed);
    unsigned end=head.load(std::memory_order_acquire);
    for (;i!=end;i=(i+1)%Queue) {
        auto cmd=queue[i];
        if (cmd.sound==Count) {
            for (auto& v:voices) v={};
            continue;
        }
        auto& v=voices[cmd.loop<0 ? Loops+nextShot++%Shots : unsigned(cmd.loop)];
        if (!cmd.left && !cmd.right) { v={}; continue; }
        if (cmd.loop<0 || !v.pcm || v.cmd.sound!=cmd.sound) {
            const auto& sample=samples[cmd.sound];
            v={reinterpret_cast<const int16_t*>(data+sample.offset),cmd,sample.length,0,0};
        } else v.cmd=cmd;
    }
    tail.store(i,std::memory_order_release);
}
}
void init(const Sample* table,const unsigned char* blob) {
    samples=table;
    data=blob;
}
void reset() { send({Count,0,0,0,-1}); }
void pause(bool on) { paused.store(on); }
void play(Sound sound,float gain,float pitch,float pan,int loop) {
    if (!samples || sound>=Count || loop>=int(Loops)) return;
    gain=fminf(1,fmaxf(0,gain))*1024;
    pan=fminf(1,fmaxf(-1,pan));
    unsigned step=unsigned(samples[sound].rate*fminf(3,fmaxf(.25f,pitch))*(65536.f/44100));
    send({sound,step,int(gain*(1-fmaxf(0,pan))),int(gain*(1+fminf(0,pan))),loop});
}
void mix(int16_t* stereo,unsigned frames) {
    consume();
    if (paused.load()) { memset(stereo,0,frames*4); return; }
    int accum[Block*2];
    while (frames) {
        unsigned n=frames<Block ? frames : Block;
        memset(accum,0,n*2*sizeof(int));
        for (auto& v:voices) if (v.pcm) {
            for (unsigned i=0;i<n;i++) {
                unsigned next=v.pos+1;
                if (next==v.length) next=v.cmd.loop<0 ? v.pos : 0;
                int value=v.pcm[v.pos];
                value+=((v.pcm[next]-value)*int(v.frac>>1))>>15;
                accum[2*i]+=value*v.cmd.left;
                accum[2*i+1]+=value*v.cmd.right;
                v.frac+=v.cmd.step;
                v.pos+=v.frac>>16;
                v.frac&=65535;
                if (v.pos>=v.length) {
                    if (v.cmd.loop<0) { v={}; break; }
                    v.pos%=v.length;
                }
            }
        }
        for (unsigned i=0;i<2*n;i++) {
            int value=accum[i]>>10;
            *stereo++=value>32767 ? 32767 : value< -32768 ? -32768 : value;
        }
        frames-=n;
    }
}
#ifdef __PSP__
namespace {
int channel=-1,thread=-1;
std::atomic<unsigned> running{0};
alignas(64) int16_t buffers[2][Block*2];
int output(SceSize,void*) {
    unsigned i=0;
    while (running.load()) {
        mix(buffers[i],Block);
        if (sceAudioOutputBlocking(channel,PSP_AUDIO_VOLUME_MAX,buffers[i])<0) break;
        i^=1;
    }
    return 0;
}
}
bool start() {
    channel=sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL,Block,PSP_AUDIO_FORMAT_STEREO);
    if (channel<0) return false;
    thread=sceKernelCreateThread("StreetAudio",output,0x12,16384,PSP_THREAD_ATTR_USER,nullptr);
    running.store(1);
    if (thread>=0 && sceKernelStartThread(thread,0,nullptr)>=0) return true;
    if (thread>=0) sceKernelDeleteThread(thread);
    sceAudioChRelease(channel);
    return false;
}
void stop() {
    running.store(0);
    sceKernelWaitThreadEnd(thread,nullptr);
    sceKernelDeleteThread(thread);
    sceAudioChRelease(channel);
}
#endif
}
