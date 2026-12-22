    // CStreaming::LoadScene / CColStore::RequestCollision. The position
    // window never replaces the one used for player physics or rendering.
    struct Destination {
        struct Candidate { int id; float score; } list[PC_SCENE_MODELS]{};
        float x{},y{},z{},aheadX{},aheadY{};
        unsigned count{},cursor{},ticks{};
        int area{};
        bool scanned{};
        void begin(float px,float py,float pz,float heading,bool directional) {
            *this={};
            if (fabsf(px)>32767 || fabsf(py)>32767 || fabsf(pz)>32767) return;
            x=px; y=py; z=pz; area=world::area(); ticks=120;
            if (directional) {
                float a=fmodf(heading,360.f)/Deg;
                aheadX=-32*sinf(a); aheadY=32*cosf(a);
            }
        }
        void consider(int id,float px,float py,float pz,float radius=0) {
            const float dx=px-x,dy=py-y,dz=pz-z;
            const float ax=dx-aheadX,ay=dy-aheadY;
            const float distance=fminf(dx*dx+dy*dy,ax*ax+ay*ay)+dz*dz;
            radius=fminf(128,radius);
            if (!(distance<=(48+radius)*(48+radius))) return;
            float score=fmaxf(0,distance-radius*radius);
            unsigned i=0;
            while (i<count && list[i].id!=id) ++i;
            if (i<count && list[i].score<=score) return;
            if (i==PC_SCENE_MODELS) {
                if (list[i-1].score<=score) return;
                --i;
            } else if (i==count) ++count;
            while (i && score<list[i-1].score) { list[i]=list[i-1]; --i; }
            list[i]={id,score};
        }
        void collisions(bool flat) {
            if (!ticks || area!=world::area() || !col::available()) { ticks=0; return; }
            if (!scanned) {
                // The packed grid covers up to 15x15 cells plus dynamic sectors.
                static world::SectorView sectors[256];
                int n=world::sectorsAt(sectors,256,x,y);
                for (int i=0;i<n;i++) {
                    const auto& s=sectors[i];
                    if (s.object || s.onlineSlots) continue;
                    for (int j=0;j<s.count;j++) {
                        const auto& p=s.inst[j];
                        if (!world::visibleInArea(p.area,area) || !col::hasRecord(p.model)) continue;
                        int radius=col::nearbyRadius(p.model,p.pos,p.pos[0]>>8,p.pos[1]>>8,p.pos[2]>>8);
                        consider(p.model,p.pos[0]/4096.f,p.pos[1]/4096.f,flat ? z : p.pos[2]/4096.f,radius);
                    }
                }
                scanned=true;
            }
            for (int i=0;i<3 && cursor<count;i++) {
                if (!col::prefetchModel(list[cursor].id)) break;
                ++cursor;
            }
            if (cursor==count) ticks=0;
            else --ticks;
        }
    } sceneTarget,sceneCollision,collisionOnly;
    uint32_t nextScene{};
    void requestCollision(float x,float y) override {
        if (collisionOnly.ticks && collisionOnly.x==x && collisionOnly.y==y && collisionOnly.area==world::area()) return;
        collisionOnly.begin(x,y,0,0,false);
    }
    void beginScene(float x,float y,float z,float heading,bool directional) {
        if (!scene || mp_playing() || mp_connecting()) return;
        sceneTarget.begin(x,y,z,heading,directional);
        sceneCollision=sceneTarget;
        if (!++nextScene) ++nextScene;
    }
    void loadScene(float x,float y,float z) override { beginScene(x,y,z,0,false); }
    void loadSceneInDirection(float x,float y,float z,float heading) override { beginScene(x,y,z,heading,true); }
    uint32_t loadingScene() const override { return sceneTarget.ticks ? nextScene : 0; }
    void cancelScene(uint32_t ticket) override {
        if (ticket==nextScene) sceneTarget.ticks=sceneCollision.ticks=0;
    }
    bool tripPressed() override { return isButtonPressed(0,6) && isButtonPressed(0,11); }
    bool tripEligible(const scm::TripSkip& trip) override {
        if (!scene || mp_playing() || mp_connecting() || world::area() || playerRemote() ||
            cut.phase==cut.Playing || pc_police::detained || pc_scm::runtime().activePanel()) return false;
        const auto& car=current();
        if (!car.occupied) return trip.afterMission && player::isSwimming();
        if (car.doorSeat || !car.health || car.wreckTicks || car.stage!=Stage::Free ||
            (trip.car && !isPlayerInCar(trip.car))) return false;
        const auto& m=modelFor(car.type);
        return !m.boat() && !m.plane() && !m.rotor();
    }
    float tripGround{};
    bool prepareTrip(const scm::TripSkip& trip) override {
        if (trip.phase==scm::TripSkip::Restoring) {
            col::update(trip.x,trip.y,trip.z);
            return true;
        }
        if (sceneTarget.ticks || sceneCollision.ticks) return false;
        col::update(trip.x,trip.y,trip.z);
        col::Hit hit{};
        if (!col::groundAt(trip.x,trip.y,trip.z+3,trip.z-20,hit)) return false;
        tripGround=hit.z;
        return true;
    }
    void finishTrip(const scm::TripSkip& trip) override {
        setPlayerHeading(trip.heading);
        if (!current().occupied) return setPlayerPos(trip.x,trip.y,tripGround);
        setCarExact(selected+1,trip.x,trip.y,tripGround+modelFor(current().type).rideHeight);
        current().groundZ=tripGround;
        orbitCamera(*scene);
    }
    void serviceScene() {
        collisionOnly.collisions(true);
        auto& d=sceneTarget;
        if (!d.ticks) return;
        if (d.area!=world::area() || !--d.ticks) { cancelScene(nextScene); return; }
        sceneCollision.collisions(false);
        if (!d.scanned || sceneCollision.ticks) return;
        for (unsigned i=0;i<d.count;i++)
            if (modelState(d.list[i].id,0)==Pending) return;
        d.ticks=0;
    }
