#include "platform/pc/audio.h"
#include "platform/pc/mission_stream.h"
#include "platform/pc/audio_stream.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/multiplayer.h"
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
#include "game/scm_dialogue.h"
#ifdef __3DS__
#include <3ds.h>
#else
#include "platform/pc/sdl_output.h"
#endif
#include <initializer_list>
#include <math.h>

namespace {
float height;
pc_audio::MissionStream mission;
audio::Stats counters;
#ifdef __3DS__
bool device;
}
#else
PcAudioOutput device;
bool muted;
struct Voice {
    const aehw::Sample* sample;
    double position,step;
    float gain,pan;
};
Voice voices[aehw::SFX_CHANNELS];

// The output device owns the callback thread. Samples are immutable until device shutdown.
// Game-thread changes to the channel table are guarded by the output lock.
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
    mission.mix(out,frames);
    pc_stream::mix(out,frames);
    if (muted) { SDL_memset(buffer,0,bytes); return; }
    for (int i=0;i<frames*2;i++) out[i]=fmaxf(-1,fminf(1,out[i]));
}

struct Lock {
    Lock() { device.lock(); }
    ~Lock() { device.unlock(); }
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
bool enabled() { return bool(device); }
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
    mission.volume(level);
    pc_stream::volume(level);
    aesound::setEffectsVolume(level);
}

extern "C" void pc_sound_pause(int paused) {
#ifdef __3DS__
    if(device)for(int i=0;i<=15;i++)ndspChnSetPaused(i,paused);
#else
    if (device) device.pause(paused);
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
        SDL_AudioSpec spec{};
        spec.freq=48000;
        spec.format=AUDIO_F32SYS;
        spec.channels=2;
        spec.samples=512;
        spec.callback=mix;
        if (!device.open(spec)) return true;
        muted=false;
#endif
        aesound::init();
        ae::loadEventVolumes();
        aeped::loadSurfaceAudio();
        aeped::preload();
        aeweather::preload();
        for (unsigned i=20;i<=29;i++) aebank::pin(39,i);
        for (unsigned i:{2u,65u,68u}) aebank::pin(39,i);
        aebank::pin(143,10);
        for (unsigned i:{6u,8u,24u,26u}) aebank::pin(138,i);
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

// CAEPedAudioEntity::PlayJetPack uses the GENRL engine and thrust loops.
struct JetLoops { aesound::Sound* voices[2]; };
static JetLoops jets[2];
static void jetSound(JetLoops& loops,bool flying,float x,float y,float z,float speed,float climb) {
    const float power=fminf(1.f,fmaxf(0.f,climb/6.f)+speed*.06f);
    for (int i=0;i<2;i++) {
        auto& sound=loops.voices[i];
        // The sound pool can reclaim a virtual voice between updates.
        if (sound && (!sound->active || sound->p.client!=&sound)) sound=nullptr;
        if (!flying) {
            if (sound) sound->stop();
            sound=nullptr;
            continue;
        }
        if (!sound) {
            aesound::Params p;
            p.bank=i ? 143 : 138;
            p.id=i ? 10 : 26;
            p.owner=aesound::OWNER_PED;
            p.client=&sound;
            p.x=x; p.y=y; p.z=z+1;
            sound=aesound::play(p);
            if (!sound) continue;
        }
        sound->setPosition(x,y,z+1);
        sound->setSpeed((i ? .56f : 1.f)+power*.17f);
        sound->setVolume((i ? -19.f : -14.f)+power*5.f);
    }
}

// CAEScriptAudioEntity events shared by SCM 018C and PlayerPlaySound.
// Queue samples through the normal bank service, never read PCM in an RPC.
struct PendingCue { aesound::Params params; int event; };
static PendingCue pending[16];
static bool crane;
static unsigned variation;
static void music(int command) {
#ifndef __3DS__
    Lock guard;
#endif
    mission.command(command);
}
void stopScriptSounds() {
    crane=false;
    variation=0;
    for (auto& cue:pending) cue={};
    if (device) {
        music(0);
        aesound::cancelOwner(aesound::OWNER_SCRIPT);
    }
}
void scriptSound(int event,float x,float y,float z) {
    using E=scm::ScriptEvent;
    if (!device || !isfinite(x) || !isfinite(y) || !isfinite(z)) return;
    if (int track=E::track(event)) { music(track); return; }
    int stop=E::stops(event);
    auto clip=E::clip(event);
    float speed=E::speed(event);
    bool loop=E::loop(event);
    // CAEScriptAudioEntity::ProcessMissionAudioEvent. Control events have
    // no sample of their own. Bank zero is FEET, also used by ped falls.
    switch (event) {
    case 1002: clip={39,64}; speed=.79f; break;
    case 1019: crane=true; aebank::requestBank(44,true); return;
    case 1020: if (!crane) return; clip={44,1}; loop=true; break;
    case 1021: case 1022:
        if (!crane) return;
        if (event==1022) crane=false;
        stop=1020; clip={44,uint16_t(event-1019)}; break;
    case 1027: clip={39,19}; break;
    case 1031: clip={310,uint16_t(2+variation++%5)}; break;
    case 1100: case 1101:
        clip={39,uint16_t(70-(variation++&1))};
        if (event==1101) speed=.94f;
        break;
    case 1113: case 1118: loop=true; break;
    case 1114: case 1119: stop=event-1; break;
    case 1126: clip={345,0}; loop=true; break;
    case 1127: stop=1126; clip={345,2}; break;
    case 1147: clip={74,7}; loop=true; break;
    case 1009: case 1140: case 1148: clip={39,uint16_t(20+variation++%12)}; break;
    case 1150: clip={59,16}; break;
    case 1157: clip={143,3}; break;
    case 1159: clip={52,3}; break;
    case 1163: clip={0,0}; break;
    case 1189: clip={39,29}; break;
    case 1190: clip={143,uint16_t(78+variation++%3)}; break;
    }
    if (stop) {
        for (auto& cue:pending) if (cue.event==stop) cue={};
        aesound::cancelEvent(stop,aesound::OWNER_SCRIPT);
    }
    if ((!clip.bank && event!=1163) || clip.whole()) return;
    if (loop) {
        if (aesound::playing(event,aesound::OWNER_SCRIPT)) return;
        for (auto& cue:pending) if (cue.event==event) return;
    }
    auto queue=[&](scm::VoiceClip sound,float volume=0.f) {
        for (auto& cue:pending) if (!cue.event) {
            cue.event=event;
            auto& p=cue.params;
            p.bank=sound.bank; p.id=sound.sample;
            p.owner=aesound::OWNER_SCRIPT;
            p.event=event<=32767 ? event : -1;
            p.speed=speed;
            p.volume=volume;
            if ((!x && !y && !z) || sound.bank==59 || sound.bank==60 || event==1134 || event==1164)
                p.flags=aesound::SOUND_FRONT_END;
            else { p.x=x; p.y=y; p.z=z; }
            aebank::pin(p.bank,p.id);
            break;
        }
    };
    queue(clip,event==1113 || event==1118 ? -18.f : 0.f);
    switch (event) {
    case 1007: case 1108: case 1126: queue({clip.bank,1}); break;
    case 1128: queue({351,2}); break;
    case 1130: case 1135: queue({143,40}); break;
    case 1131: speed=.79f; queue({39,50}); break;
    case 1141: queue({39,uint16_t(20+variation++%12)}); break;
    case 1159: queue({52,2}); queue({52,1},-6); break;
    }
}
void station(const char* url,bool spatial,float x,float y,float z,float radius) {
    if (!device) return;
#ifndef __3DS__
    Lock guard;
#endif
    pc_stream::request(url,spatial,x,y,z,radius);
}
void close() {
    stopScriptSounds();
    for (auto& loops:jets) loops={};
    if (device) {
        aeweather::reset();
        for (auto& b:binding) { aeveh::destroy(b.handle); b={}; }
        aesound::cancelAll();
#ifdef __3DS__
        for(int i=0;i<aehw::SFX_CHANNELS;i++)aehw::stop(i);
        pc_stream::close();
        mission.close();
        ndspExit();
        device=false;
#else
        device.close();
        mission.close();
        pc_stream::close();
        for (auto& v:voices) v={};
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
    mission.service();
    aebank::service(800);
    for (auto& cue:pending) if (cue.event) {
        const auto& p=cue.params;
        const auto* sample=aebank::sample(aebank::find(p.bank,p.id,false));
        if (!sample && !aebank::idle()) continue;
        if (sample) aesound::play(p);
        cue={};
    }
    height=view.z;
    const float s=sinf(view.yaw),c=cosf(view.yaw),p=sinf(view.pitch),q=cosf(view.pitch);
    const float eye[]={view.x,view.y,view.z},right[]={c,-s,0},fwd[]={s*q,c*q,-p},up[]={s*p,c*p,q};
    {
#ifndef __3DS__
        Lock guard;
#endif
        if (pc_stream::update(eye,right)) mp_game::streamError();
    }
    const auto& player=player::g;
    float dist=hypotf(hypotf(view.x-player.x,view.y-player.y),view.z-player.z);
    aesound::setListener(eye,right,fwd,up,dist);
    aeweather::service();
    jetSound(jets[0],pc_jetpack::active(),player.x,player.y,player.z,player.speed,pc_jetpack::climbRate());
    // Reserve one extra emitter for the nearest other pack on handhelds.
    const bool online=mp_playing();
    const int count=online ? mp_game::capacity() : pc_ped::Capacity+pc_police::Capacity;
    const pc_ped::State* nearest=nullptr;
    float range=32.f*32.f;
    for (int i=0;i<count;i++) {
        auto* s=online ? mp_game::actor(i) : pc_ped::lookup(i+2);
        if (!s || s->special!=2 || !s->health) continue;
        float dx=s->x-view.x,dy=s->y-view.y,dz=s->z-view.z;
        float d=dx*dx+dy*dy+dz*dz;
        if (d<range) { nearest=s; range=d; }
    }
    if (nearest) jetSound(jets[1],true,nearest->x,nearest->y,nearest->z,nearest->speed,0);
    else jetSound(jets[1],false,0,0,0,0,0);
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
        a.horn=!car.alarm && !car.mods.hydraulics() && a.player && (held&SA_INPUT_HORN);
        a.alarmHorn=car.alarmHorn();
        a.siren=car.signal();
        a.skid=a.player ? tyres::volume()*3 : 0;
        a.surface=car.surface[2];
        aeveh::update(bind(i),a);
    }
    aesound::service();
}
}
