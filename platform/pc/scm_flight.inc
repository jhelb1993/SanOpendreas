// CAutoPilot orders for the offline pool. Network transforms and recordings
// take precedence. The shared PlaneOrder computes steering in SA axes.
    struct Pilot {
        enum Task { Idle, Fly, Hover, Follow, Chase, View, Land, Crash, Sail } task{};
        scm::PlaneOrder goal{};
        float ground{},radius{},arrival{},boost{},heading{},cruise=10;
        bool facing{},stable{},retract{},anchor{};
    } pilots[Capacity]{};
    unsigned pilotRemainder{};
    bool plane(int h) {
        return !isCarDead(h) && modelFor(cars[h-1].type).plane();
    }
    void landingGear(int h,bool up) override {
        if (plane(h)) pilots[h-1].retract=up;
    }
    float gearPosition(int h) override { return plane(h) ? cars[h-1].gearTravel/90.f : 0; }
    void planeStart(int h) override {
        if (!plane(h)) return;
        auto& c=cars[h-1];
        if (c.frozen || c.playback || c.mods.engineBroken || links[h-1].parent) return;
        c.contacts=0;
        c.supported=false;
        c.lateral=c.vertical=c.pitch=c.roll=c.rollRate=c.pitchRate=c.yawRate=0;
        c.gearTravel=90;
        landingGear(h,true);
        c.speed=fmaxf(25,c.speed);
        c.scriptThrottle=1;
        spinRotor(h);
    }
    void flight(int h,Pilot::Task task,scm::PlaneOrder goal,float radius=0) {
        if (mp_playing() || isCarDead(h) || isPlayerInCar(h) || links[h-1].parent ||
            !isfinite(goal.x+goal.y+goal.z+goal.low+goal.high+radius)) return;
        auto& c=cars[h-1];
        const auto& m=modelFor(c.type);
        if ((task==Pilot::Fly ? !m.plane() : !m.rotor()) ||
            (task!=Pilot::Crash && c.mods.engineBroken)) return;
        if (goal.mode==scm::PlaneOrder::Follow || task==Pilot::Chase || task==Pilot::View || task==Pilot::Follow) {
            if (doesCharExist(goal.actor)) goal.car=0;
            else if (doesCarExist(goal.car) && goal.car!=h) goal.actor=0;
            else return;
        }
        stopPlayback(h,false);
        c.stopOrder();
        auto& a=pilots[h-1];
        a.task=task;
        a.goal=goal;
        a.radius=fmaxf(0,radius);
        spinRotor(h);
        c.scriptMotion=true;
        c.coast=0;
    }
    void planeOrder(int h,const scm::PlaneOrder& g) override { flight(h,Pilot::Fly,g); }
    void heliControl(int h,int op,float value) override {
        if (isCarDead(h) || !modelFor(cars[h-1].type).rotor()) return;
        auto& a=pilots[h-1];
        switch (op) {
        case 0x0564: flight(h,Pilot::Crash,{}); break;
        case 0x07BB: a.boost=fmaxf(0,fminf(100,value)); break;
        case 0x04DF: a.stable=value!=0; break;
        case 0x0853: a.arrival=fmaxf(0,fminf(32767,value)); break;
        case 0x04D1: a.facing=false; break;
        case 0x04D0:
            a.facing=true;
            a.heading=remainderf(value,360)/Deg;
            if (!cars[h-1].playback && !links[h-1].parent) setCarHeading(h,value);
            break;
        }
    }
    void heliGoto(int h,float x,float y,float z,float low,float high) override {
        if (low>0 && z<low) z=low;
        if (high>0 && high>=low && z>high) z=high;
        flight(h,Pilot::Hover,{scm::PlaneOrder::None,x,y,z,low,high,0,0});
    }
    void heliLand(int h,float x,float y,float z,float low,float high) override {
        flight(h,Pilot::Land,{scm::PlaneOrder::None,x,y,z,low,high,0,0});
    }
    void heliFollow(int h,int actor,int car,float r) override {
        flight(h,Pilot::Follow,{scm::PlaneOrder::None,0,0,0,0,0,actor,car},r);
    }
    void heliChase(int h,int actor,int car,float r) override {
        flight(h,Pilot::Chase,{scm::PlaneOrder::None,0,0,0,0,0,actor,car},r);
    }
    void heliView(int h,int actor,int car,float low,float high) override {
        flight(h,Pilot::View,{scm::PlaneOrder::None,0,0,0,low,high,actor,car},8);
    }
    bool boat(int h) { return !isCarDead(h) && modelFor(cars[h-1].type).boat(); }
    void boatGoto(int h,float x,float y,float) override {
        if (!boat(h) || isPlayerInCar(h) || fabsf(x)>32768 || fabsf(y)>32768) return;
        auto& a=pilots[h-1];
        a.task=Pilot::Sail;
        a.goal={scm::PlaneOrder::None,x,y,0,0,0,0,0};
        auto& c=cars[h-1];
        c.scriptMotion=true;
        c.ignition=Car::Ignition::On;
    }
    void boatStop(int h) override {
        if (!boat(h)) return;
        auto& c=cars[h-1];
        pilots[h-1].task=Pilot::Idle;
        c.speed=c.lateral=c.vertical=c.yawRate=0;
        c.coast=0;
        c.scriptMotion=pilots[h-1].anchor;
        c.ignition=Car::Ignition::Off;
    }
    void boatCruise(int h,float speed) override {
        if (!boat(h)) return;
        setCruiseSpeed(h,speed);
        pilots[h-1].cruise=cars[h-1].cruise;
    }
    void boatAnchor(int h,bool on) override {
        if (!boat(h)) return;
        auto& c=cars[h-1];
        auto& a=pilots[h-1];
        a.anchor=on;
        c.scriptMotion=on || a.task==Pilot::Sail;
        if (on) c.speed=c.lateral=c.vertical=c.yawRate=0;
    }
    static float bounded(float value,float amount) { return fmaxf(-amount,fminf(value,amount)); }
    static constexpr float PilotDt=1.f/60;
    bool sail(Car& c,const Pilot& a) {
        float dx=a.goal.x-c.x,dy=a.goal.y-c.y,d=hypotf(dx,dy);
        if (d<2) { c.speed=0; return false; }
        float turn=remainderf(atan2f(-dx,dy)-c.heading,6.2831853f);
        c.heading+=bounded(turn,1.1f*PilotDt);
        float target=fminf(a.cruise,d)*fmaxf(.1f,cosf(turn));
        c.speed+=bounded(target-c.speed,4*PilotDt);
        float x=c.x-sinf(c.heading)*c.speed*PilotDt,y=c.y+cosf(c.heading)*c.speed*PilotDt,z;
        if (!water::levelAt(x,y,z)) { c.speed=0; return false; }
        c.x=x; c.y=y; c.z=z+.32f; c.lateral=c.vertical=0;
        c.roll=bounded(turn*.25f,.15f);
        return true;
    }
    bool flyPlane(Car& c,Pilot& a,scm::PlaneOrder g) {
        float pos[]={c.x,c.y,c.z},forward[]={-sinf(c.heading),cosf(c.heading),0};
        col::Hit hit{};
        if (col::groundAt(c.x,c.y,c.z+5,c.z-180,hit)) a.ground=hit.z;
        else {
            float waterZ;
            if (water::levelAt(c.x,c.y,waterZ)) a.ground=waterZ;
        }
        float throttle=c.scriptThrottle<0 ? 1 : c.scriptThrottle;
        if (g.mode==scm::PlaneOrder::Follow) {
            float v[3]{};
            if (g.actor) charVelocity(g.actor,v);
            else carVelocity(g.car,v);
            throttle=g.followCourse(pos,forward,v,throttle);
        }
        float speed=fmaxf(10,fminf(50,c.speed));
        float delta=10+25*throttle-speed;
        speed+=bounded(delta,(delta>0 ? 6 : 9)*PilotDt);
        float v[3];
        if (!g.velocity(pos,forward,a.ground,(speed-10)/25,PilotDt,v)) return false;
        float yaw=(forward[0]*v[1]-forward[1]*v[0])/(speed*PilotDt);
        c.roll+=bounded(bounded(-yaw*.7f,.6f)-c.roll,1.15f*PilotDt);
        c.heading=atan2f(-v[0],v[1]);
        c.pitch=atan2f(v[2],speed);
        c.x+=v[0]*PilotDt; c.y+=v[1]*PilotDt; c.z+=v[2]*PilotDt;
        c.speed=speed; c.vertical=v[2]; c.lateral=0;
        return true;
    }
    bool flyHeli(int h,Car& c,const Pilot& a,const scm::PlaneOrder& g) {
        if (a.task==Pilot::Crash) {
            c.vertical-=9.81f*PilotDt;
            c.z+=c.vertical*PilotDt;
            c.heading+=2.4f*PilotDt;
            c.roll+=.8f*PilotDt;
            col::Hit hit{};
            float level=0;
            if (col::groundAt(c.x,c.y,c.z+3,c.z-180,hit)) level=hit.z;
            else water::levelAt(c.x,c.y,level);
            if (c.z>level+1) return true;
            explodeCar(h);
            return false;
        }
        const float dx=g.x-c.x,dy=g.y-c.y,d=hypotf(dx,dy);
        const float radius=fmaxf(a.arrival,a.radius);
        const bool landing=a.task==Pilot::Land && d<=fmaxf(.5f,radius);
        const bool chase=a.task==Pilot::Chase;
        float z=g.z,climb=chase ? 7 : 4;
        float speed=(chase ? 22 : 12)*(1+a.boost*.01f);
        if (landing) {
            col::Hit surface{};
            if (col::groundAt(c.x,c.y,z+3,z-6,surface)) z=surface.z;
            z+=fmaxf(.5f,-modelFor(c.type).body.lower[2]);
            speed=0;
            climb=fminf(3,.5f+fabsf(c.z-z));
        } else if (a.task==Pilot::View || a.task==Pilot::Land) {
            float low=fmaxf(1,g.low),high=g.high>=low ? g.high : fmaxf(low,10);
            z+=a.task==Pilot::View ? (low+high)*.5f : fminf(high,fmaxf(low,c.z-z));
        } else if (g.actor || g.car) z+=chase ? 16 : 10;
        float yaw=remainderf(atan2f(-dx,dy)-c.heading,6.2831853f);
        if (a.facing) c.heading=a.heading;
        else if (d>.1f) c.heading+=bounded(yaw,PilotDt*(chase ? 2.6f : 1.8f));
        float gain=d>.001f ? fminf(speed,fmaxf(0,d-radius)/PilotDt)/d : 0;
        float velocity[]={dx*gain,dy*gain,bounded((z-c.z)/PilotDt,climb)};
        c.roll=landing || a.stable || a.facing || !gain ? 0 : .15f*sinf(yaw);
        c.pitch=0;
        c.x+=velocity[0]*PilotDt; c.y+=velocity[1]*PilotDt; c.z+=velocity[2]*PilotDt;
        setMotion(c,velocity,1);
        if (landing && fabsf(c.z-z)<.05f) {
            c.vertical=0; c.supported=true; c.contacts=15;
            c.ignition=Car::Ignition::Off;
            c.rotorRPM=0;
            return false;
        }
        return true;
    }
    void stepPilot(int i) {
        auto& c=cars[i];
        auto& a=pilots[i];
        if (!c.exists || !c.health) { c.scriptMotion=false; a={}; return; }
        if (c.frozen || c.playback || links[i].parent) return;
        if (a.retract && c.gearTravel<90) ++c.gearTravel;
        if (!a.retract && c.gearTravel) --c.gearTravel;
        if (a.anchor || a.task==Pilot::Idle) return;
        scm::PlaneOrder g=a.goal;
        bool valid=!c.occupied && (!c.mods.engineBroken || a.task==Pilot::Crash);
        if (g.actor) valid=valid && getCharPos(g.actor,g.x,g.y,g.z);
        if (g.car) valid=valid && getCarPos(g.car,g.x,g.y,g.z);
        if (valid && a.task!=Pilot::Sail) {
            c.spin=remainderf(c.spin+30*PilotDt,6.2831853f);
            c.supported=false;
            c.contacts=0;
        }
        if (!valid || !(a.task==Pilot::Sail ? sail(c,a) :
                        a.task==Pilot::Fly ? flyPlane(c,a,g) : flyHeli(i+1,c,a,g))) {
            a.task=Pilot::Idle;
            c.scriptMotion=false;
        }
    }
    void stepSpecialVehicles(unsigned ms) {
        pilotRemainder+=60*(ms>250 ? 250 : ms);
        while (pilotRemainder>=1000) {
            pilotRemainder-=1000;
            for (int i=0;i<Capacity;i++) {
                if (trains[i].head==i+1) stepTrain(trains[i]);
                else if (cars[i].exists && !trains[i].head) stepPilot(i);
            }
        }
    }
