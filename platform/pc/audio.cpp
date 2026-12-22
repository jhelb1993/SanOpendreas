#include "platform/pc/script_audio.h"
#include "platform/pc/script_world.h"
#include "audio/zone_track.h"
#include "game/zones.h"
#include <string.h>
#include "platform/pc/audio.h"
#include "platform/pc/scm.h"
#include "multiplayer/session.h"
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
#include "game/scm_vm.h"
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
int musicLevel=51, appliedMusicLevel=51;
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
    musicLevel=level;
    appliedMusicLevel=level;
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
        // A first swing can precede any request for the weapon bank.
        aebank::pin(ae::BANK_GENRL_WEAPONS,ae::SND_WEAPONS_WEAPON_SWIPE);
        aebank::pin(ae::BANK_GENRL_WEAPONS,ae::SND_WEAPONS_WEAPON_SWIPE_METAL);
        aebank::requestBank(ae::BANK_GENRL_BULLET_HITS,true);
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
// RPC 16 permits 16 events per tick. A layered event uses up to three voices.
static PendingCue pending[48];
static bool crane,muteHelicopters;
static bool muteInterior,ambientPaused;
static int ambientTrack,zoneTrack;
// RPC 16 owns a single replaceable mission voice (SCM slot 1).
static constexpr int NetworkVoice=32002;
static unsigned variation;
static bool uncleSamKeypad;

// CAEScriptAudioEntity forwards these commands to other audio entities.
// Their mix levels belong to the destination event in EventVol.dat.
static int mixEvent(int id) {
    switch (id) {
    case 1035: case 1153: case 1165: return 159; // garage opening
    case 1036: case 1154: case 1166: return 160;
    case 1052: case 1054: return 40;
    case 1053: case 1055: return 14;
    case 1056: return 44;
    case 1057: return 45;
    case 1058: case 1137: case 1138: case 1139: case 1149: return 43;
    case 1083: return 1;
    case 1084: return 2;
    case 1085: return 4;
    case 1133: return 46;
    case 1134: return 16;
    case 1144: return 118;
    case 1150: return 7;
    case 1157: return 145;
    case 1159: return 129;
    case 1189: return 63;
    default: return id;
    }
}

static bool singleInstance(int id) {
    return id==1012 || (id>=1042 && id<=1044) || (id>=1047 && id<=1051) ||
           id==1067 || (id>=1079 && id<=1082) || id==1122 || id==1124 ||
           id==1167 || (id>=1176 && id<=1178);
}

static void positionCue(aesound::Params& p,float x,float y,float z,bool frontend=false) {
    const bool missionBank=p.bank>=147;
    const bool stereo=missionBank && (x==-1 || x==1) && !y && !z;
    if (frontend || stereo || (!x && !y && !z) || (x==-1000 && y==-1000 && z==-1000)) {
        p.flags=aesound::SOUND_FRONT_END;
        p.x=stereo ? x : 0;
        return;
    }
    p.x=x; p.y=y; p.z=z;
    if (p.event>=1079 && p.event<=1082) p.rollOff=3;
    else p.rollOff=p.bank==44 ? 2.5f : missionBank ? 2.f : 1.f;
}

// CAEPoliceScannerAudioEntity sequences speech on one frontend voice.
// Queue the next clips up front so disk latency doesn't interrupt a word.
namespace scanner {
#include "platform/pc/scanner.inc"
constexpr int Event=32001;
struct Queue {
    scm::VoiceClip clips[44]{};
    unsigned head{},count{};
    void add(uint16_t bank,int id) {
        if (id<0 || count==44) return;
        clips[(head+count++)%44]={bank,uint16_t(id)};
        aebank::pin(bank,id);
    }
    void step() {
        if (!count || aesound::playing(Event,aesound::OWNER_SCRIPT)) return;
        auto clip=clips[head];
        const auto* data=aebank::sample(aebank::find(clip.bank,clip.sample,false));
        if (!data && !aebank::idle()) return;
        head=(head+1)%44;
        --count;
        if (!data) return;
        aesound::Params p;
        p.owner=aesound::OWNER_SCRIPT;
        p.event=Event;
        p.flags=aesound::SOUND_FRONT_END;
        p.bank=clip.bank;
        p.id=clip.sample;
        aesound::play(p);
    }
} queue;
void location(float x,float y,float z) {
    char key[9]{};
    zones::scriptName(x,y,z,false,key);
    for (const auto& d:districts) if (!strcmp(d.key,key)) {
        int16_t bounds[4];
        zones::scriptName(x,y,z,true,key);
        if (d.directions && zones::findInfo(key,bounds)>=0) {
            float dx=4*x-2*(bounds[0]+bounds[2]),dy=4*y-2*(bounds[1]+bounds[3]);
            bool vertical=fabsf(dy)>bounds[3]-bounds[1];
            if (vertical) queue.add(149,dy>0 ? 2 : 3);
            if (fabsf(dx)>bounds[2]-bounds[0]) queue.add(149,dx>0 ? 1 : 4);
            else if (!vertical) queue.add(149,0);
        }
        queue.add(147,d.sample);
        break;
    }
}
}
void crimeReport(unsigned crime,unsigned model,unsigned colour,float x,float y,float z) {
    using namespace scanner;
    static constexpr int numbers[]={0,7,5,8,2,1,1,1,0,8,10,3,8,3,10,4,5,8,9,6,6};
    static constexpr int intro[]={0,5,8,0};
    if (!device || crime<2 || crime>22 || queue.count>33) return;
    queue.add(59,24);
    queue.add(150,intro[variation++%4]);
    queue.add(151,numbers[crime-2]);
    location(x,y,z);
    if (!model) {
        queue.add(150,7);
        queue.add(150,4);
    } else if (model>=400 && model<=611) {
        const auto& v=descriptions[model-400];
        if (v.sample>=0) {
            queue.add(150,7);
            queue.add(150,v.on ? 3 : 1);
            if (v.colour && colour && colour<sizeof colours) queue.add(148,colours[colour]);
            queue.add(152,v.sample);
        }
    }
    queue.add(59,24);
}
// CAECutsceneTrackManager. The callback consumes PCM only. All file access
// and stream ownership changes stay on the main thread.
static struct {
    struct Row { int32_t ms,type; } rows[1000];
    RideClock clock;
    int track,count,next;
    bool playing,paused;
} beat;
static int background,sceneTrack;
static bool tune;
static void selectStream(int id,const char* pack=nullptr,bool paused=false) {
    if (!device) return;
#ifndef __3DS__
    Lock guard;
#endif
    mission.command(id,pack);
    if (paused) mission.pause(true);
}
static void music(int command) {
    if (command<0 && -command!=background) return;
    background=command>0 ? command : 0;
    if (!beat.playing && !tune && !sceneTrack) selectStream(background);
}
void missionAmbience(int track) {
    if (!track) {
        stopBeat();
        tune=false;
    }
    music(track);
}
void missionPassed(int id) {
    if (!device) return;
    stopBeat();
    tune=true;
    selectStream(id==2 ? 2 : 1,"game:/audio/streams/aa.dsst");
}
int missionTrack() { return mission.track(); }
unsigned rideStep(unsigned ms) {
    // PRELOAD_BEAT_TRACK 10 is the dialogue mix for the recorded police ride.
    if (!beat.playing || beat.track!=184 || mission.track()!=beat.track || mission.isPaused()) return ms;
    return beat.clock.step(ms,mission.elapsedMs());
}
bool beatPaused() { return beat.playing && mission.isPaused(); }
int beatStatus() { return beat.playing ? 3 : beat.track ? 2 : 0; }
void stopBeat() {
    if (beat.playing) selectStream(background);
    beat.track=beat.count=beat.next=0;
    beat.playing=beat.paused=false;
}
void preloadBeat(int id) {
    static constexpr int tracks[]={180,175,178,179,177,175,175,175,175,176,184,183,182,181};
    stopBeat();
    if (!device || unsigned(id)>=sizeof tracks/sizeof *tracks) return;
    beat.track=tracks[id];
    char path[48];
    snprintf(path,sizeof path,"game:/audio/streams/%d.dbet",beat.track);
    if (FILE* f=files::open(path,"rb")) {
        uint16_t h[4];
        if (fread(h,1,8,f)==8 && !memcmp(h,"DBET",4) && h[2]==1 && h[3]<=1000 &&
            fread(beat.rows,sizeof beat.rows[0],h[3],f)==h[3]) beat.count=h[3];
        fclose(f);
    }
}
void playBeat() {
    if (!beat.track || beat.playing) return;
    tune=false;
    beat.clock={};
    beat.playing=true;
    selectStream(beat.track,"game:/audio/streams/beats.dsst",beat.paused);
}
void pauseBeat(bool pause) {
    beat.paused=pause;
    if (!beat.playing) return;
#ifndef __3DS__
    Lock guard;
#endif
    mission.pause(pause);
}
void beatProximity(int offset,int& time,int& type,int& index) {
    time=type=0;
    index=-1;
    if (!beat.playing || offset < -10 || offset>=10) return;
    const int ms=mission.elapsedMs();
    while (beat.next<beat.count && beat.rows[beat.next].ms<ms) ++beat.next;
    const int i=beat.next+offset;
    if (i<0 || i>=beat.count) return;
    index=i;
    time=beat.rows[i].ms-ms;
    type=beat.rows[i].type;
}
void stopScriptSounds() {
    zoneTrack=0;
    scanner::queue={};
    muteHelicopters=muteInterior=ambientPaused=false;
    ambientTrack=0;
    crane=uncleSamKeypad=false;
    variation=0;
    for (auto& cue:pending) cue={};
    if (device) {
        missionAmbience(0);
        aesound::cancelOwner(aesound::OWNER_SCRIPT);
    }
}
void networkSound(unsigned event,float x,float y,float z) {
    if (!device || event>45400 || (event && (!isfinite(x) || !isfinite(y) || !isfinite(z)))) return;
    if (!event || event>=2000) {
        // CLEAR_MISSION_AUDIO before LOAD, POSITION and PLAY. This also
        // cancels a sample still waiting in the bank loader.
        for (auto& cue:pending) if (cue.event==NetworkVoice) cue={};
        aesound::cancelEvent(NetworkVoice,aesound::OWNER_SCRIPT);
        if (!event) {
            muteInterior=false;
            ambientTrack=0;
            music(0);
            return;
        }
        const auto clip=scm::VoiceClip::script(event);
        if (!clip.bank || clip.sample>=aebank::numSounds(clip.bank)) return;
        for (auto& cue:pending) if (!cue.event) {
            cue.event=NetworkVoice;
            auto& p=cue.params;
            p.bank=clip.bank; p.id=clip.sample;
            p.event=NetworkVoice; p.owner=aesound::OWNER_SCRIPT;
            positionCue(p,x,y,z);
            aebank::pin(p.bank,p.id);
            break;
        }
    } else if (event==1) {
        muteInterior=true;
        ambientPaused=mp_game::radarSession().world.interior!=0;
        if (ambientTrack && ambientPaused) music(-ambientTrack);
    } else if (event<1000) {
        ambientTrack=int(event);
        ambientPaused=muteInterior && mp_game::radarSession().world.interior;
        music(ambientPaused ? 0 : ambientTrack);
    } else scriptSound(int(event),x,y,z);
}
void scriptSound(int event,float x,float y,float z) {
    using E=scm::ScriptEvent;
    if (!device || !isfinite(x) || !isfinite(y) || !isfinite(z)) return;
    if (int track=E::track(event)) { ambientTrack=0; music(track); return; }
    int stop=E::stops(event);
    auto clip=E::clip(event);
    if (event>=1800 && event<=1829) {
        // Mission slot events name a bank, never a playable sample.
        if (event==1804 || event==1823) uncleSamKeypad=event==1823;
        const auto bank=scm::VoiceClip::mission(event);
        if (bank.whole()) aebank::requestBank(bank.bank,false);
        return;
    }
    float speed=E::speed(event);
    bool loop=E::loop(event);
    // CAEScriptAudioEntity::ProcessMissionAudioEvent. Control events have
    // no sample of their own. Bank zero is FEET, also used by ped falls.
    switch (event) {
    case 1000: case 1001: muteHelicopters=event==1000; return;
    // CAEScriptAudioEntity::ProcessMissionAudioEvent intentionally ignores
    // these IDs. They are not SCRIPT archive sample numbers.
    case 1003: case 1004: case 1013: case 1015: case 1023: case 1024: case 1037: case 1038:
    case 1040: case 1091: case 1092: case 1093: case 1094: case 1096:
    case 1099: case 1106: case 1112: case 1146: case 1160: return;
    case 1002: clip={39,64}; speed=.79f; break;
    case 1010: clip.sample=variation++%3; break;
    case 1017: clip.sample=3+variation++%3; break;
    case 1028: if (uncleSamKeypad) clip={345,3}; break;
    case 1176: speed=.38f; break;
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
    if (loop || singleInstance(event)) {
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
            p.volume=ae::defaultVolume(mixEvent(event))+volume;
            if (event==1164) positionCue(p,sound.sample ? 1.f : -1.f,0,0);
            else positionCue(p,x,y,z,sound.bank==59 || sound.bank==60 || event==1134);
            aebank::pin(p.bank,p.id);
            break;
        }
    };
    float gain=0;
    if (event==1113 || event==1118) gain=-18;
    if (event==1135) gain=5;
    if (event==1136) gain=-3;
    if (event==1144) gain=-6;
    queue(clip,gain);
    switch (event) {
    case 1007: case 1108: case 1126: queue({clip.bank,1}); break;
    case 1081: queue({clip.bank,0}); break;
    case 1128: queue({351,2}); break;
    case 1164: queue({clip.bank,1}); break;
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
    sceneTrack=0;
    initialized=false;
    counters={};
}

void event(const Car& c,aeveh::Event kind,float strength) {
    if (!device) return;
    aeveh::event(bind(int(&c-cars)),kind,c.x,c.y,c.z,strength);
}

void update(const pc_world_view& view,unsigned held) {
    if (!device) return;
    const int requested=pc_scm::cutsceneTrack();
    if (requested!=sceneTrack) {
        sceneTrack=requested;
        if (requested) {
            stopBeat();
            tune=false;
            selectStream(requested,"game:/audio/streams/cutscene.dsst");
        } else selectStream(background);
    }
    // Let network streams keep ownership while connected.
    if (!mp_playing() && !mp_connecting()) {
        const auto& p=player::g;
        const int track=audiozones::track(pc_scm::audioZone(p.x,p.y,p.z));
        if (track!=zoneTrack) {
            if (zoneTrack>0) music(-zoneTrack);
            if (track>0) music(track);
            zoneTrack=track;
        }
    } else if (zoneTrack) {
        if (zoneTrack>0 && !ambientTrack) music(-zoneTrack);
        zoneTrack=0;
    }
    if (muteInterior && ambientTrack && mp_playing()) {
        bool inside=mp_game::radarSession().world.interior!=0;
        if (inside!=ambientPaused) music(inside ? -ambientTrack : ambientTrack);
        ambientPaused=inside;
    }
    // SET_MUSIC_DOES_FADE affects the local music channel only.
    int volume=musicLevel;
    if (!mp_playing() && !mp_connecting())
        volume=pc_scm::rules().presentation.musicVolume(volume,pc_scm::runtime().fade().alpha);
    if (volume!=appliedMusicLevel) {
#ifndef __3DS__
        Lock guard;
#endif
        mission.volume(volume);
        appliedMusicLevel=volume;
    }
    mission.service();
    if ((beat.playing || tune) && mission.finished()) {
        tune=false;
        beat.playing=false;
        stopBeat();
        selectStream(background);
    }
    aebank::service(800);
    scanner::queue.step();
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
            if ((muteHelicopters || pc_scm::rules().muteHelis) && modelFor(car.type).rotor()) continue;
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
