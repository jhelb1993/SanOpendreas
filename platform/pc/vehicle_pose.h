#pragma once
#include "game/anim.h"
#include "platform/pc/car.h"

namespace pc_car {
anim::Clip vehicleClip(const Model& model,int motion,unsigned seat);
void seatPoint(const Model& model,unsigned seat,float (&at)[3]);
void entryPoint(const Model& model,unsigned seat,int side,float (&at)[3]);
void poseOffset(const Model& model,unsigned seat,int side,int motion,float phase,float (&at)[3]);
}
