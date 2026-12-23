// CTrain. The engine owns the controller and every member references the
// engine by its one-based pool handle. Removing a slot invalidates the link.
    ScriptRails rails{};
    struct Train {
        int head{},number{},type{},track{};
        float distance{},speed{};
        scm::TrainControl control{};
        unsigned wait{},bend{};
        bool stops{},derailed{},released{};
    } trains[Capacity]{};
    Train* engine(int h) {
        if (!doesCarExist(h)) return nullptr;
        int head=trains[h-1].head;
        return doesCarExist(head) && trains[head-1].head==head ? &trains[head-1] : nullptr;
    }
    void detachCoach(int h) {
        if (trains[h-1].head==h) {
            for (int i=0;i<Capacity;i++) if (trains[i].head==h) {
                trains[i]={};
                cars[i].scriptMotion=false;
                cars[i].released=true;
            }
        }
        trains[h-1]={};
    }
    int carriage(int h,int number) override {
        auto* t=engine(h);
        if (!t || scm::trainModel(t->type,number)<0) return -1;
        for (int i=0;i<Capacity;i++)
            if (trains[i].head==t->head && trains[i].number==number && cars[i].exists) return i+1;
        return -1;
    }
    int caboose(int h) override {
        auto* t=engine(h);
        if (!t) return -1;
        int n=0;
        while (scm::trainModel(t->type,n+1)>0) ++n;
        return carriage(h,n);
    }
    static void placeRailCar(Car& c,const ScriptRails::Track& track,float d,float sign,float speed) {
        const auto& body=modelFor(c.type).body;
        // Sample both bogies to follow bends and gradients.
        const float half=sign*fmaxf(1,.35f*(body.upper[1]-body.lower[1]));
        auto a=track.at(d-half),b=track.at(d+half);
        c.x=(a.x+b.x)*.5f;
        c.y=(a.y+b.y)*.5f;
        c.z=(a.z+b.z)*.5f-body.lower[2];
        c.heading=atan2f(a.x-b.x,b.y-a.y);
        c.pitch=atan2f(b.z-a.z,hypotf(b.x-a.x,b.y-a.y));
        c.roll=c.yawRate=c.rollRate=c.pitchRate=c.lateral=0;
        c.speed=speed*50*cosf(c.pitch);
        c.vertical=speed*50*sinf(c.pitch);
        c.supported=true;
        c.contacts=15;
        c.scriptMotion=true;
    }
    bool positionTrain(Train& t,bool sweep=false) {
        const auto& track=rails.tracks[t.track];
        float sign=t.control.reverse ? -1.f : 1.f;
        float d=t.distance,tail=0;
        for (int n=0;scm::trainModel(t.type,n)>0;n++) {
            int id=carriage(t.head,n);
            if (id<1) { d-=sign*19; continue; }
            auto& c=cars[id-1];
            const auto& body=modelFor(c.type).body;
            if (n) d-=sign*fmaxf(1,body.upper[1]-tail+.35f);
            tail=body.lower[1];
            const Car before=c;
            placeRailCar(c,track,d,sign,t.speed);
            if (sweep && sweepContact(before,c,c)) {
                const float remaining=c.speed/(50*fmaxf(.25f,cosf(c.pitch)));
                t.speed=t.speed*remaining>0 ? copysignf(fminf(fabsf(t.speed),fabsf(remaining)),t.speed) : 0.f;
                return false;
            }
        }
        return true;
    }
    int createTrain(int type,float x,float y,float z,bool forward) override {
        if (mp_playing() || unsigned(type)>15 || !isfinite(x+y+z)) return 0;
        float distance=0;
        int track=rails.nearest(x,y,z,distance);
        if (track<0) return 0;
        int head=0;
        for (int n=0;scm::trainModel(type,n)>0;n++) {
            int h=createCar(scm::trainModel(type,n),x,y,z);
            if (!h) {
                if (head) finishTrains(head,true);
                return 0;
            }
            if (!n) head=h;
            auto& t=trains[h-1];
            t.head=head;
            t.type=type;
            t.number=n;
            t.track=track;
            t.distance=distance;
            t.control.reverse=!forward;
            cars[h-1].ignition=Car::Ignition::On;
        }
        positionTrain(trains[head-1]);
        return head;
    }
    void finishTrains(int h,bool destroy) override {
        auto* target=engine(h);
        if (h && !target) return;
        for (int i=0;i<Capacity;i++) {
            auto& t=trains[i];
            if (t.head!=i+1 || (target && &t!=target) || (t.released && !h)) continue;
            if (!destroy) { t.released=true; continue; }
            for (int j=0;j<Capacity;j++)
                if (j!=i && trains[j].head==i+1) deleteCar(j+1);
            deleteCar(i+1);
        }
    }
    void removeTrains() override {
        for (int i=0;i<Capacity;i++) if (trains[i].head==i+1) finishTrains(i+1,true);
    }
    void setTrainPos(int h,float x,float y,float z) override {
        auto* t=engine(h);
        if (!t) return;
        int track=rails.nearest(x,y,z,t->distance);
        if (track<0) return;
        t->track=track;
        t->derailed=false;
        t->wait=t->bend=0;
        positionTrain(*t);
    }
    void trainSpeed(int h,float speed,bool cruise) override {
        auto* t=engine(h);
        if (!t || t->derailed || isCarDead(t->head)) return;
        t->control.cruising=cruise;
        t->control.target=fmaxf(-1,fminf(1,speed*.02f));
        if (!cruise) {
            if (speed) t->wait=0;
            t->speed=t->control.target;
            positionTrain(*t);
        }
    }
    bool trainClockwise(int h) override {
        const auto* t=engine(h);
        return t && t->control.reverse==((!t->speed && t->control.cruising ? t->control.target : t->speed)<0);
    }
    bool trainDerailed(int h) override {
        const auto* t=engine(h);
        return t && t->derailed;
    }
    void trainStops(int h,bool on) override {
        if (auto* t=engine(h)) {
            t->stops=on;
            if (!on) t->wait=0;
        }
    }
    float station(Train& t,bool skip,bool& allowed) {
        const auto& track=rails.tracks[t.track];
        allowed=false;
        if (t.track || track.count!=926 || t.derailed) return -1;
        return scm::nextTrainStation(t.distance,track.length,trainClockwise(t.head),getIntStat(181),skip,
                                     allowed,[&](unsigned n) { return track.nodes[n].d; });
    }
    bool trainStation(int h,bool skip) override {
        auto* t=engine(h);
        if (!t) return false;
        bool open;
        float d=station(*t,skip,open);
        if (skip && open) {
            t->distance=d;
            t->speed=0;
            t->wait=t->stops ? 120 : 0;
            positionTrain(*t);
        }
        return open;
    }
    void stepTrain(Train& t) {
        auto& c=cars[t.head-1];
        if (t.released && hypotf(c.x-player::g.x,c.y-player::g.y)>160) {
            finishTrains(t.head,true);
            return;
        }
        if (t.derailed || !c.health || c.frozen || c.playback) return;
        if (t.wait) { --t.wait; return; }
        const auto& track=rails.tracks[t.track];
        if (t.control.cruising) {
            float accel=fminf(.003f,fmaxf(.0005f,modelFor(c.type).handling.engine_accel*2.5f));
            t.speed=t.control.step(t.speed,accel);
        } else t.speed*=.997f;
        if (t.stops && t.speed) {
            bool open;
            float d=station(t,true,open);
            if (open) {
                float gap=track.wrap(trainClockwise(t.head) ? d-t.distance : t.distance-d);
                t.speed=scm::TrainControl::approach(t.speed,gap);
                if (gap<=fabsf(t.speed)*50/60) { trainStation(t.head,true); return; }
            }
        }
        const float previous=t.distance;
        t.distance=track.wrap(t.distance+(t.control.reverse ? -t.speed : t.speed)*50/60);
        if (!positionTrain(t,true)) {
            t.distance=previous;
            positionTrain(t);
            return;
        }
        if (fabsf(t.speed)<.44f) { t.bend=0; return; }
        auto a=track.at(t.distance-15),b=track.at(t.distance+15),p=track.at(t.distance);
        float bend=(a.x+b.x-2*p.x)*cosf(c.heading)+(a.y+b.y-2*p.y)*sinf(c.heading);
        if (fabsf(bend)*t.speed*t.speed*2500<6*225) { t.bend=0; return; }
        if (++t.bend<4) return;
        t.derailed=true;
        for (int j=0;j<Capacity;j++) if (trains[j].head==t.head) {
            cars[j].scriptMotion=false;
            cars[j].coast=70;
            cars[j].supported=false;
        }
    }
