// Run with tools/tests/mp_radio.py on the loopback interface.
#include "platform/pc/audio_stream.h"
#include <SDL.h>
#include <cassert>
#include <cmath>
#include <cstdio>

int main(int argc,char** argv) {
    char url[80];
    const char* port=argc>1 ? argv[1] : "17932";
    snprintf(url,sizeof url,"http://127.0.0.1:%s/radio.mp3",port);
    const float eye[3]{},right[]={1,0,0};
    auto check=[&](float x,bool spatial,bool audibleLeft,bool audibleRight) {
        pc_stream::request(url,spatial,x,0,0,10);
        float energy[2]{};
        unsigned consumed=0;
        for (unsigned t=0;t<1500 && consumed<8192;t++) {
            assert(!pc_stream::update(eye,right));
            float stereo[1024]{};
            unsigned before=pc_stream::played();
            pc_stream::mix(stereo,512);
            consumed+=pc_stream::played()-before;
            for (int j=0;j<1024;j++) {
                assert(std::isfinite(stereo[j]) && fabsf(stereo[j])<=1);
                energy[j&1]+=stereo[j]*stereo[j];
            }
            SDL_Delay(2);
        }
        printf("x=%g spatial=%d frames=%u energy=%g,%g\n",x,spatial,consumed,energy[0],energy[1]);
        assert(consumed>=8192);
        assert((energy[0]>1)==audibleLeft && (energy[1]>1)==audibleRight);
    };
    check(0,false,true,true);
    check(5,true,false,true);
    check(-5,true,true,false);
    check(11,true,false,false);
    snprintf(url,sizeof url,"http://127.0.0.1:%s/radio.ogg",port);
    check(0,false,true,true);
    check(-5,true,true,false);
    snprintf(url,sizeof url,"http://127.0.0.1:%s/radio.wav",port);
    check(0,false,true,true);
    check(5,true,false,true);
    snprintf(url,sizeof url,"http://127.0.0.1:%s/mono.wav",port);
    check(0,false,true,true);
    pc_stream::volume(0);
    check(0,false,false,false);
    snprintf(url,sizeof url,"http://127.0.0.1:%s/bad.wav",port);
    pc_stream::request(url,false,0,0,0,10);
    bool rejected=false;
    for (int t=0;t<1500 && !rejected;t++) {
        rejected=pc_stream::update(eye,right);
        SDL_Delay(2);
    }
    assert(rejected);
    pc_stream::stop();
    float silence[128]{};
    pc_stream::mix(silence,64);
    for (float sample:silence) assert(!sample);
    pc_stream::close();
}
