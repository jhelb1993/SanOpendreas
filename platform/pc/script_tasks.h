#pragma once

namespace pc_ped {
void moveOrder(int h,int op,int target,float x,float y,float z,int mode,int ms,float radius,float angle=0);
void leaveFlee(int h,float x,float y,float z);
void scanner(int h,unsigned mask);
void stay(int h,bool on);
void dive(int h,float x,float y,int ms);
bool walkingToGoal(int h);
bool diving(int h);
}
