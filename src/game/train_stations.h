#pragma once

#include <stdint.h>

namespace scm {
// CTrain::FindNextStation. Indices in the original 926-node tracks.dat.
// An availability query considers the immediate stop, while a skip or
// automatic station approach searches for the next unlocked city.
template<class Distance>
float nextTrainStation(float from,float length,bool forward,int cities,bool skip,
                       bool& allowed,Distance distance) {
    struct Stop { uint16_t node; uint8_t cities; };
    static constexpr Stop stops[]={{58,2},{106,2},{330,0},{370,0},{596,1},{822,2}};
    allowed=false;
    float best=length+1,result=-1;
    for (auto s:stops) {
        const bool open=cities>=s.cities;
        if (skip && !open) continue;
        const float d=distance(s.node);
        float delta=forward ? d-from : from-d;
        if (delta<=.01f) delta+=length;
        if (delta<best) { best=delta; result=d; allowed=open; }
    }
    return result;
}
}
