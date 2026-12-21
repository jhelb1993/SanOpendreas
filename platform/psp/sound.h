#pragma once
#include <stdint.h>

namespace sfx {
enum Sound : unsigned {
    StepL,StepR,Swipe,Punch,Shot,ShotLow,ShotTail,Quiet,Smg,SmgLow,Reload,
    DoorOpen,DoorClose,Starter,Crash,PedHit,Skid,Siren,Idle,Rev,GreenIdle,GreenRev,FireLoop,Explosion,BlastBass,
    RifleShot,RifleTail,ShotgunShot,ShotgunLow,ShotgunTail,RifleReload,ShellReload,NrgIdle,NrgRev,Count
};
struct Sample { unsigned offset,length,rate; };
constexpr unsigned Loops=6;
void init(const Sample*,const unsigned char*);
void reset();
void play(Sound sound,float gain,float pitch=1,float pan=0,int loop=-1);
void mix(int16_t* stereo,unsigned frames);
bool start();
void stop();
void pause(bool);
}
