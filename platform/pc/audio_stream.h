#pragma once

// One server station. Main-thread control runs under the audio device lock.
namespace pc_stream {
void request(const char* url,bool spatial,float x,float y,float z,float radius);
void stop();
void close();
void volume(int level);
bool update(const float eye[3],const float right[3]); // reports a failed stream once
void mix(float* stereo,int frames);
unsigned played();
}
