#pragma once
#include "session.h"
#include <cstdio>

namespace mp {
// Opt in by creating an empty CSV beside the converted world. Record only
// aggregate counters, never server, player or login information.
class StreamProfile {
    bool checked{},enabled{};
    unsigned frames{},worst{},peakWorld{};
    uint64_t elapsed{};
public:
    void sample(const Session& game,const char* path,unsigned frameUs) {
        if (game.phase!=Phase::Playing) {
            frames=worst=peakWorld=elapsed=0;
            return;
        }
        if (!checked) {
            checked=true;
            auto* f=std::fopen(path,"r+");
            if (!f) return;
            if (!std::fseek(f,0,SEEK_END) && std::ftell(f)==0)
                std::fputs("frames,mean_us,max_us,world_peak_bytes,managed_bytes,players,queued_players,vehicles,queued_vehicles,objects,queued_objects\n",f);
            enabled=std::fclose(f)==0;
            return; // Skip the first frame after joining.
        }
        if (!enabled || !frameUs) return;
        ++frames;
        elapsed+=frameUs;
        if (frameUs>worst) worst=frameUs;
        const unsigned world=mem::tagBytes(mem::TAG_WORLD);
        if (world>peakWorld) peakWorld=world;
        if (elapsed<5000000) return;
        const auto c=game.streamCounts();
        auto* f=std::fopen(path,"a");
        if (!f) { enabled=false; return; }
        const int written=std::fprintf(f,"%u,%u,%u,%u,%zu,%u,%u,%u,%u,%u,%u\n",
            frames,unsigned(elapsed/frames),worst,peakWorld,mem::stats(mem::REGION_STREAM).used,
            c.players,c.queuedPlayers,c.vehicles,c.queuedVehicles,c.objects,c.queuedObjects);
        enabled=std::fclose(f)==0 && written>0;
        frames=worst=peakWorld=elapsed=0;
    }
};
}
