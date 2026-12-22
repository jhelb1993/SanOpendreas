#pragma once
#include "platform/pc/car.h"
#include "game/traffic_route.h"
#include "game/player.h"

namespace pc_car {
// CCarCtrl. Distances in metres, PC speed in m/s, shared rules in 50 Hz units.
// SET_CAR_TRACTION scales the route controller's acceleration and braking.
// As in the DS path follower, steering authority saturates at double grip.
inline void steerTraffic(Car& car,float wanted,float turn,bool chase,bool pullUp=false) {
    const float grip=car.aiTraction;
    const bool running=car.engineOn();
    if (!running) wanted=0;
    float accel=(chase ? .1f : .045f)*grip;
    // 09E9 uses the VM's finite charge and cTransmission's nitrous
    // multiplier. The route's speed target still protects junctions.
    if (running && accel>0 && car.speed>2.5f && wanted>car.speed+accel &&
        car.mods.boost(false)) accel*=2;
    // Reserve the harder stop for a patrol pulling up to dismount.
    const float brake=(pullUp ? .25f : .18f)*grip;
    car.speed+=fmaxf(-brake,fminf(accel,wanted-car.speed));
    // cTransmission::CalculateGearForSimpleCar changes one gear per tick.
    const auto& model=modelFor(car.type);
    if (running) {
        const auto& gear=model.gears[car.gear];
        if (car.speed>gear.up && car.gear<model.handling.gears) ++car.gear;
        else if (car.speed<gear.down && car.gear>0) --car.gear;
    }
    car.steer=fmaxf(-.55f,fminf(.55f,turn));
    const float limit=fabsf(car.speed)/60*.32f*fminf(grip,2.f);
    car.heading+=fmaxf(-limit,fminf(limit,turn));
}

// eCarDrivingStyle, set by SCM 00AE. Modes 5 and 6 avoid cars
// while still respecting signals.
constexpr bool obeySignals(int style) {
    return style!=2 && style!=3 && style!=4;
}

struct Junction {
    bool committed,waiting;
    float limit(unsigned ticks,bool east,bool signal,float d2,bool blocked=false) {
        waiting=false;
        if (committed || d2>256) return 100;
        if (blocked || (signal && veh::stopForLight(veh::trafficPhase(ticks,east)))) {
            waiting=true;
            return veh::approachSpeed(d2)*50;
        }
        if (d2<64) committed=true;
        return 100;
    }
};

struct Passing {
    int target; // 1-based pool handle, zero when following the lane
    bool returning;

    // Look ahead in road coordinates so steering into the passing lane
    // cannot make oncoming traffic disappear from the safety check.
    float steer(const Car& c,const veh::TrafficRoute& route,float remaining,
                bool junction,unsigned style) {
        float rx=route.laneX/1.35f,ry=route.laneY/1.35f;
        float offset=(c.x-route.targetX)*rx+(c.y-route.targetY)*ry;
        float nearest=16,passed=0;
        bool clear=true;
        int candidate=0;
        for (int i=0;i<Capacity;i++) {
            const auto& b=cars[i];
            if (!b.exists || b.noCollision || &b==&c || fabsf(c.z-b.z)>2) continue;
            float dx=b.x-c.x,dy=b.y-c.y;
            float along=dy*rx-dx*ry,side=dx*rx+dy*ry+offset;
            float alignment=cosf(b.heading)*rx+sinf(b.heading)*ry;
            if (i+1==target) passed=along;
            if (side< -1.15f && side> -5.3f && along> -9 && along<(alignment<0 ? 65 : 30))
                clear=false;
            if (fabsf(side)>1.15f || along<0 || along>=nearest) continue;
            nearest=along;
            candidate=0;
            if (b.stage!=Stage::Free || alignment<.9f || (b.traffic && b.speed<.5f)) continue;
            if (veh::passWindow(along,remaining,b.speed/50,false) ||
                veh::slowPass(style,along,remaining,b.speed/50,false)) candidate=i+1;
        }
        if (!current().occupied) {
            float dx=player::g.x-c.x,dy=player::g.y-c.y;
            if (fabsf(player::g.z-c.z)<2 && fabsf(dx*rx+dy*ry+offset+3)<1.8f &&
                fabsf(dy*rx-dx*ry)<25) clear=false;
        }
        if (!target && candidate && clear && !junction && nearest>=9) {
            target=candidate;
            passed=nearest;
        }
        if (!target) return 0;
        if (!cars[target-1].exists || passed< -7 || remaining<64 || junction ||
            (!clear && passed>5.5f)) returning=true;
        if (returning && fabsf(offset)<.15f) { *this={}; return 0; }
        return returning ? 0 : -3.1f;
    }
};
}
