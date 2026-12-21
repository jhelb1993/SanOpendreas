#pragma once
#include "world.h"
#include "sound.h"

namespace street {
constexpr unsigned Cop=4, PedCount=Cop+1, Patrol=PedCount+3, BMX=Patrol+1, NRG=BMX+1, Cash=NRG+1, Colt=Cash+1, Models=Colt+11, Steps=12, MaxBytes=22*1024*1024;
struct Node {
    int16_t x,y,z;
    uint16_t link[4]; // zero terminates, otherwise one-based
};
enum Component : unsigned { Chassis, Left, Right, LF, RF, LR, RR, Components, Hood=Components, Glass, BentLeft, BentRight, BentHood, BrokenGlass, MeshCount };
enum Action : unsigned { Open, Enter, Shut, Leave, Close, Actions };
constexpr unsigned DoorSteps=8, Jump=2*Actions+1, Punch=Jump+3, Fire=Punch+2, Reload=Fire+1;
constexpr unsigned Hit=Reload+1, Fall=Hit+1, RifleFire=Fall+1, RifleLoad=RifleFire+1;
constexpr unsigned ShellFire=RifleLoad+1, ShortFire=ShellFire+1, ShellLoad=ShortFire+1, Throw=ShellLoad+1;
constexpr unsigned Pedal=Throw+1, BMXStill=Pedal+1, NrgRide=BMXStill+1, NrgStill=NrgRide+1;
constexpr unsigned BmxMount=NrgStill+1, NrgMount=BmxMount+2, Bunny=NrgMount+2;
constexpr unsigned BmxBack=Bunny+1, NrgBack=BmxBack+1, BmxForward=NrgBack+1, NrgForward=BmxForward+1, BikeFall=NrgForward+1, GetUp=BikeFall+1;
constexpr unsigned CarLeft=GetUp+1, CarRight=CarLeft+1, BikeLeft=CarRight+1, BikeRight=BikeLeft+1, BikeFront=BikeRight+1;
constexpr unsigned PullOut=BikeFront+1, RollLeft=PullOut+1, RollRight=RollLeft+1, JumpRight=RollRight+1;
constexpr unsigned Plant=JumpRight+1, Duck=Plant+1, DuckMove=Duck+1, Finisher=DuckMove+1, Stomp=Finisher+1, Clips=Stomp+1;
// Three mounted poses always sample frame zero. Reuse the other 21 frames.
constexpr unsigned samples(unsigned k) {
    if (k==BMXStill || k==NrgRide || k==NrgStill || k==Duck) return 1;
    // Reallocate twelve door samples to two melee clips without growing the mesh pool.
    if (k==Open || k==Close || k==Open+Actions || k==Close+Actions) return 5;
    if (k==Finisher || k==Stomp) return 6;
    return k==JumpRight || k==Plant ? 6 : DoorSteps;
}
constexpr unsigned actionStart(unsigned k) {
    unsigned start=4*Steps;
    for (unsigned i=0;i<k;i++) start+=samples(i);
    return start;
}
constexpr unsigned HeroFrames=actionStart(Clips);
static_assert(HeroFrames==4*Steps+JumpRight*DoorSteps);
constexpr unsigned NpcSteps=6, PedHit=1+Steps, PedPunch=PedHit+2*NpcSteps;
constexpr unsigned PedRun=PedPunch+NpcSteps, PedFire=PedRun+NpcSteps, PedFrames=PedFire+NpcSteps;
constexpr unsigned DriverVertices=1104;
constexpr unsigned DriverSeat=PedFire, Jacked=DriverSeat+1, StandUp=Jacked+10, DriverEnd=StandUp+5;
constexpr unsigned pedFrames(unsigned id) {
    return id==2 ? DriverEnd : id==1 || id==Cop ? PedFrames : PedFire;
}
struct Point { float x,y,z; };
struct Rig {
    Point pivot[Components]; // Chassis slot holds the right front seat
    float accel,brake,limit,reverse,lock,grip,gears,mass,loss,damage,wheelie,stoppie;
    float wheelieStability,stoppieStability,gearTop,brakeBias,tractionBias;
    unsigned handlingFlags;
};
struct Part {
    unsigned vertices,indices,pixels,count,stride,colour,component;
};
struct Motion { float stride,duration; };
struct Model { unsigned first,count,frames; Motion walk,run,sprint,idle; };
struct BodyVertex { float u,v; unsigned colour; float x,y,z; };
void body(const vw_place&,const BodyVertex*,const Batch&,const uint16_t*,const Record*,const void*);
void shadow(const vw_place&,bool car);
enum Weapon : unsigned { Fists, Pistol, Silenced, Eagle, Uzi, Tec9, Shotgun, Sawnoff, Spas, AK47, M4, Grenade, WeaponCount };
static_assert(Colt+WeaponCount-1==Models);
struct Wrist { float basis[12]; };
constexpr unsigned wristBase(unsigned id) { return id==Cop ? HeroFrames+PedFrames : id ? HeroFrames : 0; }
struct Directory {
    unsigned magic,size,checksum,nodes,roads,total,parts;
    unsigned radar,icons[WeaponCount],digits,busted,letters;
    sfx::Sample samples[sfx::Count];
    Wrist hand[HeroFrames+2*PedFrames];
    Point muzzle[WeaponCount];
    unsigned temper[PedCount],fightRate[PedCount];
    float duration[Clips];
    float duckStride;
    Point landing;
    float roadGrip;
    Rig rig[Cash-PedCount];
    Model model[Models];
    Part part[384];
};
constexpr unsigned Signature=0x4f415053; // SPAO
enum class DriveAim { Off, Left, Right, Forward, Cancel };
struct Controls {
    float side,forward,turn,tilt;
    bool fast,enter,brake;
    bool jump=false,look=false,behind=false,cycle=false,centre=false;
    bool aim=false,attack=false;
    int swap=0;
    float pull=0;
    bool hop=false,freeAim=false,duck=false;
    DriveAim direction=DriveAim::Off;
};
struct Combat {
    Weapon selected;
    bool aiming,locked,reloading;
    unsigned ammo,reserve;
    float flash,hit;
    unsigned health,money;
};
enum Effect { Flash, Dust, Spark, Contact, RedLamp, BlueLamp, Smoke, Flame, Blast, EffectCount };
void effect(const Camera&,Point,Effect,float);
const Combat& combat();
enum class Balance { None, Wheelie, Stoppie };
struct Stunt {
    Balance kind;
    float seconds,metres;
    unsigned cash;
};
constexpr char StuntLetters[]="WHELISTOPM";
struct Hud {
    const void *icon,*digits;
    unsigned minutes,stars,condition;
    float heading;
    const void* busted;
    const void* letters;
    Stunt stunt;
};
Hud hud(float yaw,uint16_t* radar);
bool open(const char* path);
void reset();
Camera update(Controls input,float dt);
void draw();
bool driving();
}
