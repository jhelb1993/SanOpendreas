#include "platform/pc/audio.h"
#include "platform/pc/police.h"
#include "platform/pc/tyre_effects.h"
#include "audio/aehardware.h"
#include "audio/aebankloader.h"
#include "audio/aesoundmanager.h"
#include "audio/aeaudio.h"
#include "audio/audioengine.h"
#include "audio/aeweatheraudio.h"
#include "audio/aepedaudio.h"
#include "engine/input_bits.h"
#include "game/player.h"
#ifdef __3DS__
#include <3ds.h>
#else
#include <SDL.h>
#endif
#include <initializer_list>
#include <math.h>

namespace {
float height;
audio::Stats counters;
#ifdef __3DS__
bool device;
}
#else
SDL_AudioDeviceID device;
bool muted;
struct Voice {
    const aehw::Sample* sample;
    double position,step;
    float gain,pan;
};
Voice voices[aehw::SFX_CHANNELS];

// SDL owns the callback thread. Samples are immutable until device shutdown.
// Game-thread changes to the channel table are guarded by SDL's device lock.
void mix(void*,Uint8* buffer,int bytes) {
    auto* out=reinterpret_cast<float*>(buffer);
    SDL_memset(buffer,0,bytes);
    const int frames=bytes/int(2*sizeof(float));
    for (auto& v:voices) if (v.sample) {
        const auto& s=*v.sample;
        auto* pcm=static_cast<const int16_t*>(s.data);
        const float left=v.gain*(1-v.pan),right=v.gain*v.pan;
        for (int i=0;i<frames;i++) {
            if (v.position>=s.numSamples) {
                if (s.loopStart<0) { v.sample=nullptr; break; }
                v.position=s.loopStart+fmod(v.position-s.loopStart,s.numSamples-s.loopStart);
            }
            unsigned j=unsigned(v.position);
            unsigned next=j+1<s.numSamples ? j+1 : s.loopStart>=0 ? unsigned(s.loopStart) : j;
            const float value=pcm[j]+(pcm[next]-pcm[j])*float(v.position-j);
            out[i*2]+=value*left;
            out[i*2+1]+=value*right;
            v.position+=v.step;
        }
    }
    if (muted) { SDL_memset(buffer,0,bytes); return; }
    for (int i=0;i<frames*2;i++) out[i]=fmaxf(-1,fminf(1,out[i]));
}

struct Lock {
    Lock() { SDL_LockAudioDevice(device); }
    ~Lock() { SDL_UnlockAudioDevice(device); }
};
}

namespace aehw {
void play(int ch,const Sample& s,unsigned vol,unsigned pan,unsigned hz) {
    Lock guard;
    voices[ch]={&s,0,hz/48000.,vol/(32768.f*VOL_MAX),pan/127.f};
}
void setVolume(int ch,unsigned vol) { Lock guard; voices[ch].gain=vol/(32768.f*VOL_MAX); }
void setPan(int ch,unsigned pan) { Lock guard; voices[ch].pan=pan/127.f; }
void setFreq(int ch,unsigned hz) { Lock guard; voices[ch].step=hz/48000.; }
void stop(int ch) { Lock guard; voices[ch]={}; }
uint32_t sfxMask() { return (1u<<SFX_CHANNELS)-1; }
uint32_t activeMask() {
    Lock guard;
    uint32_t mask=0;
    for (int i=0;i<SFX_CHANNELS;i++) if (voices[i].sample) mask|=1u<<i;
    return mask;
}
}

#endif

namespace audio {
bool enabled() { return device!=0; }
float listenerZ() { return height; }
Stats& stats() { return counters; }
}

extern "C" void pc_sound_level(int level) {
    if (!device) return;
#ifdef __3DS__
    ndspSetMasterVol(level?1.f:0.f);
#else
    Lock guard;
    muted=level==0;
#endif
    aesound::setEffectsVolume(level);
}

extern "C" void pc_sound_pause(int paused) {
#ifdef __3DS__
    if(device)for(int i=0;i<aehw::SFX_CHANNELS;i++)ndspChnSetPaused(i,paused);
#else
    if (device) SDL_PauseAudioDevice(device,paused);
#endif
}

namespace pc_audio {
using namespace pc_car;
namespace {
bool initialized;
struct Binding { int handle=-1,model=0; };
Binding binding[Capacity];

int bind(int slot) {
    auto& b=binding[slot];
    int model=modelFor(cars[slot].type).ide.id;
    if (b.model!=model || b.handle<0) {
        aeveh::destroy(b.handle);
        b={aeveh::create(model),model};
    }
    return b.handle;
}
}

bool loadStep() {
    if (!initialized) {
        initialized=true;
        aebank::init();
        if (!aebank::available()) return true;
#ifdef __3DS__
        if(R_FAILED(ndspInit()))return true;
        device=true;
        ndspSetOutputMode(NDSP_OUTPUT_STEREO);
#else
        if (SDL_InitSubSystem(SDL_INIT_AUDIO)) return true;
        SDL_AudioSpec spec{};
        spec.freq=48000;
        spec.format=AUDIO_F32SYS;
        spec.channels=2;
        spec.samples=512;
        spec.callback=mix;
        device=SDL_OpenAudioDevice(nullptr,0,&spec,nullptr,0);
        if (!device) { SDL_QuitSubSystem(SDL_INIT_AUDIO); return true; }
        muted=false;
#endif
        aesound::init();
        ae::loadEventVolumes();
        aeped::loadSurfaceAudio();
        aeped::preload();
        aeweather::preload();
        for (unsigned i=20;i<=29;i++) aebank::pin(39,i);
        for (unsigned i:{2u,65u,68u}) aebank::pin(39,i);
        for (unsigned i:{6u,8u,24u}) aebank::pin(138,i);
        for (unsigned i=32;i<=43;i++) aebank::pin(138,i);
        for (unsigned i=0;i<14;i++) aebank::pin(ae::BANK_PAIN_A_CARL,i);
        aebank::requestBank(ae::BANK_GENRL_SWIMMING,true);
        aebank::requestBank(74,true);
        aebank::requestBank(52,true);
        pc_sound_pause(0);
        return false;
    }
    if (!device) return true;
    aebank::service(1500);
    return aebank::idle();
}

void close() {
    if (device) {
        aeweather::reset();
        for (auto& b:binding) { aeveh::destroy(b.handle); b={}; }
        aesound::cancelAll();
#ifdef __3DS__
        for(int i=0;i<aehw::SFX_CHANNELS;i++)aehw::stop(i);
        ndspExit();
        device=false;
#else
        SDL_CloseAudioDevice(device);
        device=0;
        for (auto& v:voices) v={};
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
#endif
    }
    aebank::releaseSamples();
    initialized=false;
    counters={};
}

void event(const Car& c,aeveh::Event kind,float strength) {
    if (!device) return;
    aeveh::event(bind(int(&c-cars)),kind,c.x,c.y,c.z,strength);
}

void update(const pc_world_view& view,unsigned held) {
    if (!device) return;
    aebank::service(800);
    height=view.z;
    const float s=sinf(view.yaw),c=cosf(view.yaw),p=sinf(view.pitch),q=cosf(view.pitch);
    const float eye[]={view.x,view.y,view.z},right[]={c,-s,0},fwd[]={s*q,c*q,-p},up[]={s*p,c*p,q};
    const auto& player=player::g;
    float dist=hypotf(hypotf(view.x-player.x,view.y-player.y),view.z-player.z);
    aesound::setListener(eye,right,fwd,up,dist);
    aeweather::service();
    // Reserve the first slot for the player, then pick the nearest emitters.
    bool chosen[Capacity]{};
    for (int k=0;k<8;k++) {
        int best=-1;
        float limit=75*75;
        for (int i=0;i<Capacity;i++) {
            const Car& car=cars[i];
            if (chosen[i] || !car.exists) continue;
            const float dx=car.x-view.x,dy=car.y-view.y;
            if (car.occupied) { best=i; break; }
            if (!car.traffic && !car.engineOn() && !car.signal() && !car.alarm && !car.wreckTicks && !burning(car) && car.stage==Stage::Free) continue;
            if (dx*dx+dy*dy<limit) { best=i; limit=dx*dx+dy*dy; }
        }
        if (best<0) break;
        chosen[best]=true;
    }
    for (int i=0;i<Capacity;i++) if (!chosen[i] && binding[i].handle>=0) {
        aeveh::destroy(binding[i].handle);
        binding[i]={};
    }
    for (int i=0;i<Capacity;i++) if (chosen[i]) {
        const auto& car=cars[i];
        const auto& h=modelFor(car.type).handling;
        aeveh::Params a{};
        a.x=car.x; a.y=car.y; a.z=car.z;
        a.speed=car.speed/50; a.maxVelocity=h.max_vel;
        a.revs=fminf(1,fmaxf(0,car.engineRatio));
        a.player=car.occupied;
        a.gas=a.player ? float(!!(held&SA_INPUT_UP)-!!(held&SA_INPUT_DOWN)) : 0;
        a.gear=car.gear;
        a.numGears=h.gears;
        a.engineOn=car.engineOn();
        a.wrecked=!car.health;
        a.onFire=burning(car);
        a.horn=!car.alarm && a.player && (held&SA_INPUT_HORN);
        a.alarmHorn=car.alarmHorn();
        a.siren=car.signal();
        a.skid=a.player ? tyres::volume()*3 : 0;
        a.surface=car.surface[2];
        aeveh::update(bind(i),a);
    }
    aesound::service();
}
}
