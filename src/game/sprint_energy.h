#pragma once

#include "game/player.h"

namespace player {

// CPlayerPedData::m_fTimeCanRun in the port's 30 Hz units. The original
// STAT_MOD_TIME_CAN_RUN and ControlButtonSprint are still external calls.
// Use the DS curve (eight seconds at stamina 100) and restart threshold.
struct SprintEnergy {
    float remaining=0;
    bool spent=false;

    float capacity() const { return 150.f+.9f*g.fitness.stamina; }
    void refill() {
        remaining=capacity();
        spent=false;
        g.sprint=100.f;
    }
    // CPlayerPed::HandleSprintEnergy and ProcessControl. Both backends
    // advance at 60 Hz. Running restores less than walking or standing.
    void tick(bool sprinting,bool running,bool neverTired,bool breaststroke=false) {
        const float maximum=capacity();
        if (remaining>maximum) remaining=maximum;
        if (sprinting) {
            if (!neverTired) {
                remaining-=.5f;
                if (remaining<=0) { remaining=0; spent=true; }
            }
        } else {
            // CTaskSimpleSwim::ProcessControlInput recovers at half rate in SWIM_SPRINT.
            remaining+=running ? .075f : breaststroke ? .125f : .25f;
            if (remaining>maximum) remaining=maximum;
            if (remaining>maximum*.4f) spent=false;
        }
        g.sprint=remaining*100.f/maximum;
    }
};

inline SprintEnergy sprintEnergy;

} // namespace player
