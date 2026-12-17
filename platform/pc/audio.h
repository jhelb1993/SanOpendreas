#pragma once
#include "platform/pc/car.h"
#include "audio/aevehicleaudio.h"

namespace pc_audio {
bool loadStep();
void close();
void update(const pc_world_view& view,unsigned held);
void event(const pc_car::Car& car,aeveh::Event event,float strength=0);
}
