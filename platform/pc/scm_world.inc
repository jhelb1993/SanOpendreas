    // CWorld::ClearCarsFromArea / ClearPedsFromArea. Preserve mission
    // entities, trains, the occupied vehicle and active seat transitions.
    void clearAmbient(const scm::FireRegion& region) override {
        if (mp_playing()) return;
        for (int i=0;i<Capacity;i++) {
            const auto& c=cars[i];
            if (!c.exists || !(c.released || c.traffic) || c.occupied || c.stage!=Stage::Free ||
                c.playback || (linked&entity_limits::vehicleBit(i)) ||
                trains[i].head || c.order.driver || !c.inArea(world::area()) ||
                !region.contains(c.x,c.y,c.z)) continue;
            deleteCar(i+1);
        }
        pc_ped::clearAmbient(region);
    }
    void parkRandomCar(const scm::CarGenerator& g) override {
        if (mp_playing() || world::area()) return;
        for (auto& c:cars)
            if (c.exists && c.inArea(0) && fabsf(c.z-g.z)<2 && hypotf(c.x-g.x,c.y-g.y)<4) return;
        const int type=chooseTrafficType(clockMs+(++parkSequence));
        if (type<0) return;
        int h=createCar(modelFor(type).ide.id,g.x,g.y,g.z+modelFor(type).rideHeight);
        if (!h) return;
        cars[h-1].released=true;
        setCarHeading(h,g.heading);
    }
    unsigned parkSequence{};
    bool spawnEmergency(int model,float x,float y,float z) override {
        int type=typeFor(model);
        return !mp_playing() && !world::area() && type>=0 && pc_car::sendUnit(type,x,y,z);
    }
    int mapObjectState(int model,float x,float y,float z,float best,bool smashedOnly,int state) override {
        return pc_scm::placementState(model,x,y,z,best,smashedOnly,state);
    }
    bool projectileIn(const scm::FireRegion& box) override { return pc_heavy::projectileIn(box); }
    // CFire::ProcessFire uses DUMMY_LIGHT_FRONT_MAIN in world space.
    bool carFirePoint(int h,float& x,float& y,float& z) override {
        if (!getCarPos(h,x,y,z)) return false;
        const auto& car=cars[h-1];
        const auto& model=modelFor(car.type);
        const auto& lamp=model.lamps[0];
        if (!model.specialized() && !model.train() && (lamp[0] || lamp[1] || lamp[2])) {
            deckPoint(car,lamp,x,y,z);
            z+=.15f;
        }
        return true;
    }
    // Keep fire rolls independent from SCM random-number opcodes.
    uint32_t fireSeed=0x73ad86b1u;
    uint32_t fireRoll() {
        fireSeed^=fireSeed<<13;
        fireSeed^=fireSeed>>17;
        fireSeed^=fireSeed<<5;
        return fireSeed;
    }
    bool fireSpread(const scm::WorldEffects::Slot& fire,float& x,float& y,float& z) {
        auto unit=[&]() { return float(fireRoll()>>8)/16777216.f; };
        const float range=2.f+unit();
        x+=(2.f*unit()-1.f)*range;
        y+=(2.f*unit()-1.f)*range;
        // CCreepingFire::TryToStartFireAtCoors. Only use resident collision.
        col::Hit hit;
        if (!col::groundAt(x,y,z+1,z-10,hit) || hit.nz<.55f) return false;
        float level;
        if (!fire.area && water::levelAt(x,y,level) && hit.z<=level) return false;
        const float a[]={fire.x,fire.y,fire.z+.45f}, b[]={x,y,hit.z+.45f};
        z=hit.z;
        return !col::castSegment(a,b,hit);
    }
    // CFire::ProcessFire. A released fire loses one strength level every
    // seven seconds after its initial lifetime. Preserve excess elapsed time.
    static void ageGroundFire(scm::WorldEffects::Slot& f,uint32_t ms) {
        if (f.scriptedFire()) {
            f.remaining=ms<f.remaining ? f.remaining-ms : 0;
            return;
        }
        while (ms>=f.remaining) {
            if (f.size<=1) { f={}; return; }
            ms-=f.remaining;
            --f.size;
            f.remaining=7000;
        }
        f.remaining-=ms;
    }
    void rollGroundFires(scm::WorldEffects& fx) {
        using FX=scm::WorldEffects;
        unsigned freeSlots=0,active=0;
        for (int i=0;i<FX::Count;++i) {
            const auto& f=fx.slots[i];
            if (f.kind==FX::Free) ++freeSlots;
            if (f.playing && !f.owner && f.spread && f.area==world::area()) active|=1u<<i;
        }
        // Use the start-of-step set so children cannot branch immediately.
        for (int i=0;active;++i,active>>=1) if (active&1) {
            auto& f=fx.slots[i];
            // CFireManager::PlentyFiresAvailable reserves room for explicit fires.
            if (freeSlots>=6 && !(fireRoll()&127)) {
                float x=f.x,y=f.y,z=f.z;
                if (fireSpread(f,x,y,z)) {
                    auto* child=fx.allocate(FX::Fire,x,y,z,f.area);
                    if (!child) return;
                    --freeSlots;
                    child->handle=0;
                    child->playing=true;
                    child->scriptChild=f.scriptedFire();
                    child->size=1;
                    child->remaining=20000+fireRoll()%6000;
                    child->depth=f.depth+1;
                    child->generations=f.generations;
                    child->spread=child->depth<child->generations;
                }
            }
            if (f.size>2 || (fireRoll()&15)) continue;
            const unsigned other=fireRoll()%FX::Count;
            auto& near=fx.slots[other];
            if (&near==&f || !near.playing || near.owner || near.scriptedFire() ||
                near.size>1 || near.area!=f.area) continue;
            const float dx=f.x-near.x,dy=f.y-near.y,dz=f.z-near.z;
            if (dx*dx+dy*dy+dz*dz>=3.5f*3.5f) continue;
            ++f.size;
            if (f.remaining<7000) f.remaining=7000;
            if (near.generations-near.depth>f.generations-f.depth) {
                f.depth=near.depth;
                f.generations=near.generations;
            }
            near={};
            ++freeSlots;
            if (other>unsigned(i)) active&=~(1u<<(other-i));
        }
    }
    bool advanceGroundFires(scm::WorldEffects& fx,uint32_t ms) override {
        if (!ms) return true;
        bool spread=false;
        for (int i=0;i<scm::WorldEffects::Count;++i) {
            const auto& f=fx.slots[i];
            if (f.playing && !f.owner && f.spread && f.area==world::area()) { spread=true; break; }
        }
        auto age=[&](uint32_t elapsed) {
            for (int i=0;i<scm::WorldEffects::Count;++i) {
                auto& f=fx.slots[i];
                if (f.playing && !f.owner) ageGroundFire(f,elapsed);
            }
        };
        // Limit collision work after a long stall but always age the full interval.
        if (spread && !mp_playing() && !mp_connecting()) {
            uint32_t step=20-fx.clock%20;
            for (int n=0;n<50 && ms>=step;++n) {
                age(step);
                ms-=step;
                rollGroundFires(fx);
                step=20;
            }
        }
        if (ms) age(ms);
        return true;
    }
    // CFire::ProcessFire and CTaskComplexOnFire::ComputeFireDamage.
    // Accumulate fractional HP in the slot, independent of frame duration.
    bool stepFire(scm::WorldEffects::Slot& fire,uint32_t ms) override {
        if (!ms || mp_playing() || mp_connecting()) return true;
        const int h=fire.owner;
        auto loss=[&](unsigned perSecond,unsigned divisor=1000) {
            const uint64_t units=fire.burnMs+uint64_t(ms)*perSecond;
            fire.burnMs=units%divisor;
            return int(units/divisor);
        };
        if (h<0) {
            // Script-owned flames alone do not start the engine fuse.
            auto& c=cars[-h-1];
            if (!fire.handle && pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Fire))
                c.health=vehicle_action::afterHit(c.health,loss(60));
            return true;
        }
        const auto* ped=h==1 ? nullptr : pc_ped::lookup(h);
        if (!ped && h!=1) return true;
        const auto rules=ped ? scm::EntityRules{ped->rules} : pc_scm::rules().player;
        if (!rules.allows(scm::EntityRules::Fire)) {
            if (!fire.handle) fire={};
            return true;
        }
        if (charInAnyCar(h)) {
            int car=carUsing(h);
            if (doesCarExist(car)) {
                auto& c=cars[car-1];
                const auto& model=modelFor(c.type);
                if (!model.specialized() && !model.train() && model.ide.id!=407 && model.ide.id!=544 &&
                    c.health>75 && pc_scm::rules().allowsCar({c.rules},scm::EntityRules::Fire)) c.health=75;
            }
        }
        // 50 time steps per second times 0.5, with the player's 0.33 multiplier.
        const int amount=loss(ped ? pc_ped::defencePercent(ped->model) : 33,4000);
        if (!amount) return true;
        auto& damage=pc_scm::runtime().damage;
        damage.record(scm::Parent::Char,h,scm::Parent::None,0);
        damage.setCause(scm::Parent::Char,h,37);
        Host::damageChar(h,amount,true);
        if (isCharDead(h)) pc_scm::runtime().effects.detach(h);
        return true;
    }
    void playerFireExposure(scm::WorldEffects& fx) override {
        if (mp_playing() || mp_connecting() || isPlayerDead() || isPlayerInAnyCar() ||
            pc_scm::mountedCar() || !pc_scm::rules().player.allows(scm::EntityRules::Fire) ||
            fx.attached(1)) return;
        const auto& p=player::g;
        for (const auto& s:fx.slots) {
            if (s.kind!=scm::WorldEffects::Fire || !s.playing || s.owner<0 || s.area!=world::area()) continue;
            float dx=p.x-s.x,dy=p.y-s.y,dz=p.z-s.z;
            if (dx*dx+dy*dy+dz*dz>=1.2f) continue;
            if (auto* burn=fx.allocate(scm::WorldEffects::Fire,p.x,p.y,p.z,s.area)) {
                burn->handle=0;
                burn->owner=1;
                burn->playing=true;
                burn->remaining=7000;
                burn->size=1;
            }
            break;
        }
    }
    void extinguishFires(const scm::FireRegion& r) override {
        if (mp_playing() || mp_connecting()) return;
        for (auto& c:cars) {
            if (!c.exists || !c.inArea(world::area()) || !r.contains(c.x,c.y,c.z)) continue;
            if (c.health>0 && burning(c)) c.health=vehicle_action::FireThreshold;
            c.burnTicks=c.wreckTicks=0;
        }
    }
    int extraFires(const scm::FireRegion& r,scm::WorldEffects& effects) override {
        int count=0;
        for (int i=0;i<Capacity;i++) {
            const auto& c=cars[i];
            if (c.exists && c.inArea(world::area()) && burning(c) &&
                r.contains(c.x,c.y,c.z) && !effects.attached(-i-1)) ++count;
        }
        return count;
    }

    // CAudioZones. Sphere zones take precedence over intersecting boxes.
    struct AudioZone {
        char name[9];
        int id;
        bool enabled;
        scm::FireRegion bounds;
    } zones[256]{};
    unsigned zoneCount{};
    void loadAudioZones(FILE* file) {
        zoneCount=0;
        if (!file) return;
        char line[256];
        bool active=false;
        while (zoneCount<256 && fgets(line,sizeof line,file)) {
            if (!strncasecmp(line,"auzo",4)) { active=true; continue; }
            if (!strncasecmp(line,"end",3)) { active=false; continue; }
            if (!active) continue;
            auto& zone=zones[zoneCount];
            auto& b=zone.bounds;
            int on=0;
            int n=sscanf(line," %8[^, ], %d, %d, %f, %f, %f, %f, %f, %f",zone.name,&zone.id,&on,
                &b.x,&b.y,&b.z,&b.a,&b.b,&b.c);
            if (n!=7 && n!=9) continue;
            b.sphere=n==7;
            zone.enabled=on!=0;
            ++zoneCount;
        }
        fclose(file);
    }
    void switchAudioZone(const char* name,bool on) override {
        for (unsigned i=0;i<zoneCount;i++)
            if (!strcasecmp(name,zones[i].name)) zones[i].enabled=on;
    }
    int zoneAt(float x,float y,float z) const {
        int box=-1;
        for (unsigned i=0;i<zoneCount;i++) {
            const auto& a=zones[i];
            if (!a.enabled || !a.bounds.contains(x,y,z)) continue;
            if (a.bounds.sphere) return a.id;
            if (box<0) box=a.id;
        }
        return box;
    }
