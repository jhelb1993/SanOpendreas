#pragma once
#include "session.h"
#include <cmath>

namespace mp {
// Packet 211 contains no passenger impulse. Compare successive driver
// velocities, including the first 209 when the same driver falls off.
// Never derive a crash from a render correction or a change of owner.
struct BikePassenger {
    unsigned bike{},driver{};
    uint32_t stamp{};
    Spawn pos{};
    float velocity[3]{};
    int health{};

    bool impact(const Vehicle& v,uint32_t now,float* delta) {
        if (v.correction || v.spawned || !v.hp || now-v.updated>250 ||
            (!v.loose && v.driverId==65535)) {
            bike=0;
            return false;
        }
        const unsigned source=v.loose ? v.source : v.driverId;
        const bool same=bike && bike==v.id && source==driver;
        if (same && stamp==v.updated && !v.loose) return false;
        bool hit=false;
        if (same && v.updated-stamp<=250 && !v.healthDirty && v.hp<health &&
            hypotf(v.pos.x-pos.x,v.pos.y-pos.y)<12 && fabsf(v.pos.z-pos.z)<4) {
            for (int k=0;k<3;k++) delta[k]=v.velocity[k]-velocity[k];
            hit=true;
        }
        bike=v.loose ? 0 : v.id;
        driver=source;
        stamp=v.updated;
        pos=v.pos;
        health=v.hp;
        for (int k=0;k<3;k++) velocity[k]=v.velocity[k];
        return hit;
    }
};

// Render and collision bodies share one position. Advance by packet velocity
// first, then ease only the residual error toward the bounded prediction.
struct VehicleFollow {
    uint32_t sample{};
    unsigned driver=65535;
    float remaining{};

    // CPhysical::ApplyCollision already changed the body's velocity. Retain
    // that response only until the next driver sample or the prediction limit.
    void contact(const Vehicle& v,uint32_t now,float dt,bool pushed,
                 float vx,float vy,float* motion) {
        const bool same=driver==v.driverId && sample==v.updated;
        driver=v.driverId;
        sample=v.updated;
        if (!same || v.correction || v.loose || driver==65535 || now-sample>=150) {
            remaining=0;
            return;
        }
        if (pushed) remaining=.1f;
        if (remaining<=0) return;
        const float weight=fmaxf(0,1-dt/remaining);
        remaining=fmaxf(0,remaining-dt);
        const float x=vx-motion[0],y=vy-motion[1];
        const float limit=12.f;
        const float scale=weight*limit/fmaxf(limit,hypotf(x,y));
        motion[0]+=x*scale;
        motion[1]+=y*scale;
    }

    static float advance(const Vehicle& v,uint32_t now,const Spawn& p,const float* motion,
                         float dt,bool moving,bool fresh,float& x,float& y,float& z) {
        const float dx=p.x-x,dy=p.y-y,dz=p.z-z;
        const float speed=hypotf(motion[0],motion[1]);
        const float t=v.renderBlend(hypotf(dx,dy),dz,speed,dt,moving,fresh);
        if (t>=1) {
            x=p.x; y=p.y; z=p.z;
            return 1;
        }
        const float travel=moving ? dt*(1-t) : 0;
        float sx=dx*t+motion[0]*travel,sy=dy*t+motion[1]*travel;
        // A delayed position can trail the rendered car while velocity
        // still points forward. Remove only small backwards steps along
        // that axis. Keep lateral corrections and actual reversals.
        if (moving && speed>.1f) {
            const float along=dx*motion[0]+dy*motion[1];
            // Dampen timing jitter along the travel axis without delaying
            // steering, vertical corrections or a server teleport.
            const float v2=speed*speed;
            if (speed>1 && along>-.12f*v2 && along<.6f*v2) {
                const float residual=along-v2*dt;
                const float gain=dt/(.1f+dt);
                const float catchup=fminf(2*dt*v2,gain*residual);
                const float correction=(catchup-t*residual)/v2;
                sx+=motion[0]*correction;
                sy+=motion[1]*correction;
            }
            const float dot=sx*motion[0]+sy*motion[1];
            float adjust=0;
            if (dot<0 && along>=-speed*(.25f+.12f*speed)) adjust=-dot;
            // Do not advance beyond the frozen endpoint during a packet gap.
            // Otherwise the first frame with zero velocity pulls the car back.
            if (dot>along) {
                const float seconds=fmaxf(0,.15f-(now-v.updated)*.001f);
                const float left=fmaxf(0,6.f-hypotf(p.x-v.pos.x,p.y-v.pos.y));
                const float limit=along+speed*fminf(left,speed*seconds);
                if (dot>limit && dot>0) adjust=fmaxf(0,limit)-dot;
            }
            sx+=adjust*motion[0]/(speed*speed);
            sy+=adjust*motion[1]/(speed*speed);
        }
        x+=sx; y+=sy; z+=dz*t+motion[2]*travel;
        return t;
    }
};
}
