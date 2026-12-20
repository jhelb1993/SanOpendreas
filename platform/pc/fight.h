#pragma once
#include "game/melee.h"
#include "game/anim.h"

namespace pc_fight {
// Origin at fist height. A nearer wall or pedestrian takes precedence.
bool strikeCar(int attacker,float x,float y,float z,float heading,float reach,int damage);
// CTaskSimpleFight uses melee.dat groups 4..7, 15 and 16.
// The final column in each row is the stance, separate from the strikes.
struct Style {
    unsigned id, count, first, idle;
    const char* archive;
    const char* names[4];
};
constexpr Style styles[]={
    {4,3,1136,1142,nullptr,{"PED:FIGHTA_1","PED:FIGHTA_2","PED:FIGHTA_3","PED:FIGHTIDLE"}},
    {5,3,472,477,"fight_b.ifp",{"FIGHT_B:FIGHTB_1","FIGHT_B:FIGHTB_2","FIGHT_B:FIGHTB_3","FIGHT_B:FIGHTB_IDLE"}},
    {6,3,482,488,"fight_c.ifp",{"FIGHT_C:FIGHTC_1","FIGHT_C:FIGHTC_2","FIGHT_C:FIGHTC_3","FIGHT_C:FIGHTC_IDLE"}},
    {7,3,494,499,"fight_d.ifp",{"FIGHT_D:FIGHTD_1","FIGHT_D:FIGHTD_2","FIGHT_D:FIGHTD_3","FIGHT_D:FIGHTD_IDLE"}},
    {15,2,504,1142,"fight_e.ifp",{"FIGHT_E:FIGHTKICK","FIGHT_E:FIGHTKICK_B",nullptr,nullptr}},
    {16,1,1165,1142,nullptr,{"PED:GUN_BUTT",nullptr,nullptr,nullptr}}
};
inline int index(unsigned id) {
    for (int i=1;i<6;i++) if (styles[i].id==id) return i;
    return 0;
}
inline const char* pose(unsigned id,bool& strike) {
    for (auto& s:styles) {
        if (id-s.first<s.count) { strike=true; return s.names[id-s.first]; }
        if (id==s.idle) return s.names[3];
    }
    return nullptr;
}
inline bool attack(unsigned id) { bool hit=false; pose(id,hit); return hit; }
inline const melee::Info& move(int group,int step) {
    constexpr static melee::Info extra[]={
        {"FIGHTkick",6,16,.5f,melee::LEVEL_L,8,8},
        {"FIGHTkick_B",10,99,.5f,melee::LEVEL_HL,20,8},
        {"GUN_BUTT",7,99,.5f,melee::LEVEL_L,10,2}
    };
    return group<4 ? melee::move(group,step) : extra[group==4 ? step : 2];
}
inline int next(int group,unsigned mask,int current) {
    if (!(mask&((1u<<styles[group].count)-1))) mask=7;
    for (int i=current+1;i<int(styles[group].count);i++) if (mask&(1u<<i)) return i;
    return -1;
}
// CTaskComplexFallAndGetUp. Face down uses getup_front.
bool fall(bool faceDown,int ms);
bool recovering();
void cancelFall();
void interruptKnife();
inline bool knocksDown(unsigned animation) {
    for (int group=0;group<6;group++) {
        const unsigned step=animation-styles[group].first;
        if (step>=styles[group].count) continue;
        const auto hit=move(group,step).hitType;
        return hit==1 || hit==2;
    }
    return false;
}
int active();
anim::Clip clip(int group,int step);
int duration(int group,int step);
}
