#pragma once
#include <3ds.h>
#include <citro3d.h>
#include <cstdio>

namespace ctr {
struct Metrics {
    u64 start = 0, submit = 0;
    double cpu = 0, gpu = 0, interval = 0;
    unsigned samples = 0;
    float cpuMs = 0, gpuMs = 0;

    // Count simulation and submission, excluding the blocking FrameBegin.
    static double ms(u64 ticks) { return ticks * (1000.0 / SYSCLOCK_ARM11); }
    void sample(u64 begin, u64 wait, u64 resume) {
        if (start) {
            interval += ms(begin - start);
            cpu += ms(submit - start);
            gpu += C3D_GetDrawingTime();
            ++samples;
        }
        start = begin;
        submit = svcGetSystemTick() - (resume - wait);
    }
    void publish() {
        if (samples) {
            cpuMs = cpu / samples;
            gpuMs = gpu / samples;
        }
        interval = cpu = gpu = 0;
        samples = 0;
    }
};
} // namespace ctr
