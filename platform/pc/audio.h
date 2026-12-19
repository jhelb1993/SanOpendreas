#pragma once
#include "platform/pc/car.h"
#include "audio/aevehicleaudio.h"

namespace pc_audio {
bool loadStep();
void crimeReport(unsigned crime,unsigned model,unsigned colour,float x,float y,float z);
void scriptSound(int event,float x,float y,float z);
void networkSound(unsigned event,float x,float y,float z);
void stopScriptSounds();
void station(const char* url=nullptr,bool spatial=false,float x=0,float y=0,float z=0,float radius=0);
void close();
void update(const pc_world_view& view,unsigned held);
void event(const pc_car::Car& car,aeveh::Event event,float strength=0);
}
