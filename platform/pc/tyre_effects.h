#pragma once

namespace pc_car::tyres {
void close();
void slip(float x,float y,float z,float intensity,float heading,float side);
void tick(bool lowEnd);
void draw();
float volume();
int smokeCount();
}
