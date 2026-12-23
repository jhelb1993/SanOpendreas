#pragma once
#include <stdint.h>

namespace scm {
// SET_DRUNK_INPUT_DELAY (03FD) delays the driving axis in simulation ticks.
struct SteeringDelay {
    uint8_t delay{}, cursor{};
    // CPad::GetSteeringLeftRight indexes the current sample and nine older ones.
    static constexpr int Samples=10;
    int16_t history[Samples]{};
    void set(int ticks) {
        delay=uint8_t(ticks<0 ? 0 : ticks>=Samples ? Samples-1 : ticks);
    }
    void clear() {
        for (auto& value:history) value=0;
        cursor=0;
    }
    int sample(int value) {
        history[cursor]=int16_t(value);
        const int result=history[(cursor+Samples-delay)%Samples];
        if (++cursor==Samples) cursor=0;
        return result;
    }
};
inline uint8_t drunkenness(int n) {
    return uint8_t(n<0 ? 0 : n>255 ? 255 : n);
}
}
