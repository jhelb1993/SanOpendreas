// VehicleHost methods. CVehicleRecording and CGarage share their data
// structures with the DS host. Pool handles are one-based here.
    carrec::Bank recordings{};
    carrec::Track tracks[Capacity]{};
    char recordingPath[PATH_MAX]{};
    scm::Garages bays{};
    unsigned garageRemainder{};
    struct Generator {
        scm::CarGenerator spec{};
        int remaining{}, vehicle{};
        unsigned wait{};
    } generators[32]{};
    unsigned generatorCount{};
    struct Paint { char name[24]; uint8_t type, second; int count, first; } paints[212]{};
    int values[212]{};
    FILE* mapList{};
    bool metadataReady{};
    void resetVehicles() {
        rails.clear();
        entrancesUsed=playerEntry=outsideDoor=0; doorLatch=false;
        zoneCount=parkSequence=0; entriesDisabled=false;
        playerLook={};
        for (auto& train:trains) train={};
        for (auto& pilot:pilots) pilot={};
        pilotRemainder=0;
        for (auto& c:cars) c.scriptMotion=false;
        if (mapList) fclose(mapList);
        mapList=nullptr;
        metadataReady=false;
        for (auto& t:tracks) t.stop();
        recordings.reset(*this);
        recordingPath[0]=0;
        generatorCount=garageRemainder=0;
        bays={};
        for (auto& c:cars) c.playback=false;
    }
    void loadCarMetadata(original_world& map) {
        auto& files=map.files;
        // CVehicleModelInfo::LoadVehicleColours and handling prices also
        // apply to models outside the current mesh cache.
        memset(paints,0,sizeof paints);
        memset(values,0,sizeof values);
        uint8_t* bytes=nullptr;
        size_t size=0,count=0,n=0;
        vehparse_ide_entry* ide=nullptr;
        vehparse_handling_entry* handling=nullptr;
        if (gamefiles_read_file(&files,"data/vehicles.ide",&bytes,&size)) {
            vehparse_ide((char*)bytes,size,&ide,&count);
            free(bytes);
        }
        if (gamefiles_read_file(&files,"data/handling.cfg",&bytes,&size)) {
            vehparse_handling((char*)bytes,size,&handling,&n);
            free(bytes);
        }
        for (size_t i=0;i<count;i++) {
            const int k=ide[i].id-400;
            if (unsigned(k)>=212) continue;
            paints[k].type=ide[i].type;
            snprintf(paints[k].name,sizeof paints[k].name,"%.23s",ide[i].model);
            for (size_t j=0;j<n;j++) if (!strcasecmp(handling[j].name,ide[i].handling)) {
                values[k]=handling[j].value;
                break;
            }
        }
        free(ide);
        free(handling);
        char path[PATH_MAX],line[512];
        auto open=[&](const char* file)->FILE* {
            return gamefiles_resolve(&files,file,path) ? fopen(path,"rb") : nullptr;
        };
        loadAudioZones(open("data/maps/audiozon.ipl"));
        if (auto* f=open("data/carcols.dat")) {
            int width=0;
            while (fgets(line,sizeof line,f)) {
                char* name=strtok(line," ,\t\r\n");
                if (!name || *name=='#') continue;
                if (!strcmp(name,"car")) { width=2; continue; }
                if (!strcmp(name,"car4")) { width=4; continue; }
                if (!strcmp(name,"end")) { width=0; continue; }
                if (!width) continue;
                for (auto& row:paints) if (!strcasecmp(name,row.name)) {
                    int colors=0;
                    while (auto* token=strtok(nullptr," ,\t\r\n")) {
                        if (*token<'0' || *token>'9') break;
                        if (!colors) row.first=atoi(token);
                        if (colors==1) row.second=uint8_t(atoi(token));
                        ++colors;
                    }
                    row.count=colors/width;
                    break;
                }
            }
            fclose(f);
        }
        mapList=open("data/gta.dat");
        if (!mapList) {
            if (auto* f=open("data/script_placements.ipl")) {
                readPlacements(f,map);
                fclose(f);
                linkEntranceAreas();
                bays.reset();
            }
        }
        if (!gamefiles_resolve(&files,"data/paths/carrec.img",recordingPath)) recordingPath[0]=0;
    }
    // Match the reverse doors inferred by enex_pack after all IPLs load.
    void linkEntranceAreas() {
        for (unsigned i=0;i<entrancesUsed;++i) {
            auto& e=entrances[i];
            if (e.source || e.pos[2]<900 || !e.name[0]) continue;
            for (unsigned j=0;j<entrancesUsed;++j) {
                const auto& other=entrances[j];
                if (!other.source && other.area && other.area!=13 && !strncmp(e.name,other.name,8)) {
                    e.source=other.area;
                    break;
                }
            }
        }
    }
    void readPlacements(FILE* f,const original_world& map) {
        char line[512];
        while (fgets(line,sizeof line,f)) {
            if (!strncmp(line,"enex",4)) {
                while (fgets(line,sizeof line,f) && strncmp(line,"end",3)) readEntrance(line,map);
                continue;
            }
            if (strncmp(line,"grge",4)) continue;
            // Only retain the small garage section of each IPL.
            char section[4096]="grge\n";
            size_t used=5;
            while (fgets(section+used,sizeof section-used,f)) {
                if (!strncmp(section+used,"end",3)) break;
                used+=strlen(section+used);
                if (used>=sizeof section-1) break;
            }
            bays.parse(section);
        }
    }
    // Run as part of the vehicle loading job. Scan at most one IPL per
    // step, retaining only compact garage and entrance records.
    bool loadVehicleData(original_world& map) {
        auto& files=map.files;
        if (!metadataReady) {
            loadCarMetadata(map);
            metadataReady=true;
            return false;
        }
        if (mapList) {
            char path[PATH_MAX],line[512];
            while (fgets(line,sizeof line,mapList)) {
                char file[256];
                if (sscanf(line," IPL %255s",file)!=1) continue;
                for (char* ch=file;*ch;ch++) if (*ch=='\\') *ch='/';
                const char* ext=strrchr(file,'.');
                if (!ext || strcasecmp(ext,".ipl")) continue;
                if (!gamefiles_resolve(&files,file,path)) return false;
                auto* f=fopen(path,"rb");
                if (!f) continue;
                readPlacements(f,map);
                fclose(f);
                return false;
            }
            fclose(mapList);
            mapList=nullptr;
            linkEntranceAreas();
            bays.reset();
        }
        return true;
    }
    int modelValue(int id) override { return id>=400 && id<=611 ? values[id-400] : 0; }
    int carColourCount(int h) override {
        int id=carInfo(h).model;
        return id>=400 && id<=611 ? paints[id-400].count : 0;
    }
    scm::Garages* garages() override { return &bays; }
    void setCanRespray(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].noRespray=!on;
    }
    bool takeRespray(int h) override {
        if (!doesCarExist(h) || !cars[h-1].resprayed) return false;
        cars[h-1].resprayed=false;
        return true;
    }
    void stepGarages(unsigned ms) {
        if (!bays.count) return;
        garageRemainder+=ms*60;
        int ticks=int(garageRemainder/1000);
        garageRemainder%=1000;
        auto& c=current();
        for (int i=0;i<bays.count;i++) {
            auto& g=bays.entries[i];
            bool near=g.near(int(player::g.x*8),int(player::g.y*8),16*8);
            g.advance(g.open(bays.noSprays) && (g.door==scm::Garage::Open || near),false,ticks);
        }
        if (!c.occupied || !c.health || c.doorSeat || world::area()) { bays.leave(); return; }
        float pos[]={c.x,c.y,c.z};
        int id=carInfo(selected+1).model;
        int fee=bays.quote(selected,selected+1,pos,getMoney(),!c.noRespray && !emergencyVehicle(id),
                           c.health<1000 || c.damaged || wantedLevel(),carStopped(selected+1));
        if (fee<0) { bays.cancel(); return; }
        if (bays.repairing!=selected) { bays.repairing=selected; bays.delay=1500; }
        bays.delay-=int(ms);
        if (bays.delay>0) return;
        addMoney(-fee);
        repair(c);
        suspendWanted();
        if (id>=400 && id<=611 && paints[id-400].count) changeCarColour(selected+1,paints[id-400].first,c.secondaryColor);
        c.resprayed=true;
        bays.serviced=selected;
        bays.cancel();
    }
    void setCarOrientation(int h,const scm::ObjectPose& pose) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        const auto& r=pose.basis[0];
        const auto& f=pose.basis[1];
        const auto& u=pose.basis[2];
        // Invert ObjectPose::rotate, including the vertical right-axis case.
        float xy=hypotf(r[0],r[1]);
        c.roll=atan2f(-r[2],xy);
        c.heading=xy>1.e-5f ? atan2f(r[1],r[0]) : atan2f(-f[0],f[1]);
        c.pitch=xy>1.e-5f ? atan2f(f[2],u[2]) : 0;
        c.rollRate=c.pitchRate=c.yawRate=0;
    }
    void setMotion(Car& c,const float* v,float scale) {
        float s=sinf(c.heading),co=cosf(c.heading);
        c.speed=(co*v[1]-s*v[0])*scale;
        c.lateral=(co*v[0]+s*v[1])*scale;
        c.vertical=v[2]*scale;
    }
    void releaseLinked(int h,const float* v,bool spin) override {
        if (!doesCarExist(h) || mp_playing()) return;
        auto& c=cars[h-1];
        if (c.frozen) return;
        if (v) {
            float velocity[3];
            carVelocity(h,velocity);
            for (int k=0;k<3;k++) velocity[k]+=v[k];
            setMotion(c,velocity,1);
        }
        if (spin) c.yawRate=1;
        c.coast=70;
    }
    void freezeCar(int h,bool on) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        c.frozen=on;
        if (on) {
            c.speed=c.lateral=c.vertical=c.pitchRate=c.rollRate=c.yawRate=0;
            c.coast=0;
        }
    }
    void loadCarCollision(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].skipStreaming=!on;
    }
    bool carWaitingCollision(int h) override {
        return doesCarExist(h) && !cars[h-1].skipStreaming && col::nearPending();
    }
    void wakeCar(int h) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        c.scriptedLift=c.mods.hydraulics();
        if (!c.held()) c.coast=70;
    }
    void releaseCar(int h) override {
        if (!doesCarExist(h)) return;
        bays.release(h);
        auto& c=cars[h-1];
        c.scriptedLift=false;
        c.missionOwned=false;
        c.released=true;
        freezeCar(h,false);
        stopPlayback(h,false);
    }
    void everyoneLeave(int h) override {
        if (mp_playing() || !doesCarExist(h)) return;
        for (int i=-1;i<modelFor(cars[h-1].type).passengers();i++) {
            int actor=pc_ped::occupant(h,i);
            if (actor>1) pc_ped::leaveSeat(actor);
        }
        if (isPlayerInCar(h)) scriptLeave();
    }
    bool carsTouching(int a,int b) override {
        return a!=b && doesCarExist(a) && doesCarExist(b) && touching(cars[a-1],cars[b-1]);
    }
    int blockingCar(int h) override {
        if (!doesCarExist(h)) return -1;
        auto& c=cars[h-1];
        float s=sinf(c.heading),co=cosf(c.heading),best=8;
        int result=-1;
        for (int i=0;i<Capacity;i++) {
            auto& b=cars[i];
            if (!b.exists || b.noCollision || &c==&b || fabsf(c.z-b.z)>2) continue;
            float dx=b.x-c.x,dy=b.y-c.y,d=co*dy-s*dx;
            if (d>0 && d<best && fabsf(dx*co+dy*s)<2.25f) { best=d; result=i+1; }
        }
        return result;
    }
    int vehicleArea(int h) override {
        return doesCarExist(h) && cars[h-1].area>=0 ? cars[h-1].area : getArea();
    }
    void carArea(int h,int area) override { if (doesCarExist(h)) cars[h-1].area=area; }
    void directDistance(int h,int n) override { if (doesCarExist(h)) cars[h-1].directDistance=n<0 ? 24 : n>65535 ? 65535 : n; }
    void setCarRouteSeed(int h,int seed) override {
        if (doesCarExist(h)) cars[h-1].routeRandom.seed(seed);
    }
    void convoy(int h,bool on) override { if (doesCarExist(h)) cars[h-1].convoy=on; }
    void carPolicy(int h,int op,bool on) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        if (op==0x09B0) c.ignoreEntry=!on;
        else if (op==0x0428) c.avoidTransitions=on;
        else if (op==0x0466 || op==0x0714 || op==0x073B) c.lane.set(op,on);
    }
    void driveTo(int actor,int h,float x,float y,float,float speed,scm::DriveMode mode,int model,int style) override {
        h=driveVehicle(actor,h,model);
        if (!h || actor<=0 || (actor==1 && playerControlOn())) return;
        auto& c=cars[h-1];
        float rolling=c.speed;
        c.stopOrder();
        c.speed=rolling;
        bool race=mode==scm::DriveMode::Racing;
        c.mission=mode==scm::DriveMode::Straightline ? 9 : 8;
        c.order={actor,0,race ? 0x0704 : mode==scm::DriveMode::Accurate ? 0x02C2 : 0x00A7,0,x,y};
        setCruiseSpeed(h,speed);
        if (style>=0) setDrivingStyle(h,style);
    }
    void raceCar(int h,float x,float y,float z) override {
        if (!isCarDead(h)) driveTo(driverOf(h),h,x,y,z,fmaxf(16,cars[h-1].cruise),scm::DriveMode::Racing,-1,2);
    }
    void tempDrive(int actor,int h,int action,int ms) override {
        if (actor && h<=0) h=passengerCar(actor);
        if (isCarDead(h) || isPlayerInCar(h) || (actor && driverOf(h)!=actor)) return;
        cars[h-1].temporary.set(action,ms);
    }
    void moveComponent(int h,float value) override {
        if (doesCarExist(h) && isfinite(value)) cars[h-1].component=fmaxf(0,fminf(1,value));
    }
    float componentOffset(int h) override { return doesCarExist(h) ? cars[h-1].component : 0; }
    int createCarGenerator(const scm::CarGenerator& spec) override {
        if (generatorCount>=sizeof generators/sizeof *generators ||
            !isfinite(spec.x+spec.y+spec.z+spec.heading)) return 0;
        generators[generatorCount]={spec};
        return ++generatorCount;
    }
    void switchCarGenerator(int h,int amount) override {
        if (h>0 && unsigned(h)<=generatorCount)
            generators[h-1].remaining=amount<=0 ? 0 : amount>=101 ? 101 : amount;
    }
    void stepGenerators(unsigned ms) {
        for (unsigned i=0;i<generatorCount;i++) {
            auto& g=generators[i];
            if (g.wait>ms) { g.wait-=ms; continue; }
            g.wait=500;
            if (!g.remaining || doesCarExist(g.vehicle)) continue;
            auto& s=g.spec;
            float d=hypotf(s.x-player::g.x,s.y-player::g.y);
            if (d>140 || (!s.forceSpawn && d<25)) continue;
            int id=s.modelId;
            if (id==-1) id=modelFor(chooseTrafficType(clockMs+i)).ide.id;
            int type=typeFor(id);
            if (type<0) continue;
            float z=s.z<=-100 ? getGroundZ(s.x,s.y,player::g.z+1)+modelFor(type).rideHeight : s.z;
            bool blocked=false;
            for (auto& c:cars) if (c.exists && fabsf(c.z-z)<2 && hypotf(c.x-s.x,c.y-s.y)<4) blocked=true;
            if (blocked) continue;
            int h=createCar(id,s.x,s.y,z);
            if (!h) continue;
            g.vehicle=h;
            if (s.plate[0]) memcpy(cars[h-1].plate.text,s.plate,sizeof s.plate);
            cars[h-1].released=true;
            setCarHeading(h,s.heading);
            changeCarColour(h,s.prim,s.sec);
            unsigned roll=(clockMs+i)*1664525u+1013904223u;
            if (roll%100<s.lockChance) setCarLock(h,2);
            cars[h-1].alarm=(roll/100)%100<s.alarmChance;
            if (g.remaining<101) --g.remaining;
            g.wait=s.minDelay+roll%(1u+s.maxDelay-s.minDelay);
        }
    }
    void requestRecording(int id) override { if (recordingPath[0]) recordings.request(id); }
    bool recordingLoaded(int id) override { return recordings.loaded(id); }
    void removeRecording(int id) override {
        for (auto& t:tracks) if (id>0 && t.pending==id) t.stop();
        recordings.remove(*this,id);
    }
    bool playingRecording(int h) override { return !isCarDead(h) && tracks[h-1].clip; }
    void applyRecording(int h) {
        auto& t=tracks[h-1];
        auto& c=cars[h-1];
        scm::ObjectPose pose{};
        float v[3];
        auto& r=pose.basis[0];
        auto& f=pose.basis[1];
        auto& u=pose.basis[2];
        t.sample(pose.pos,r,f,v);
        for (int i=0;i<3;i++) u[i]=r[(i+1)%3]*f[(i+2)%3]-r[(i+2)%3]*f[(i+1)%3];
        setCarPos(h,pose.pos[0],pose.pos[1],pose.pos[2]);
        setCarOrientation(h,pose);
        setMotion(c,v,c.frozen ? 0 : 50);
        c.playback=true;
        const auto& frame=t.clip->frames[t.index];
        c.steer=t.paused ? 0 : frame.steering*.05f;
        c.brakeLights=t.paused || frame.brake || frame.handbrake;
    }
    void startPlayback(int h,int path,bool loop,bool ai) override {
        auto* clip=recordings.find(path);
        if (!clip || clip->released || isCarDead(h) || links[h-1].parent) return;
        auto& t=tracks[h-1];
        t.start(*clip,loop,ai);
        if (t.clip) applyRecording(h);
    }
    void stopPlayback(int h,bool finish) override {
        if (h<1 || h>Capacity) return;
        auto& t=tracks[h-1];
        if (finish && playingRecording(h)) {
            t.time=t.duration();
            t.index=t.clip->count-2;
            applyRecording(h);
        }
        t.stop();
        cars[h-1].playback=false;
    }
    void pausePlayback(int h,bool pause) override {
        if (isCarDead(h)) return;
        auto& t=tracks[h-1];
        t.paused=pause;
        if (t.clip) applyRecording(h);
    }
    void playbackSpeed(int h,float speed) override {
        if (isCarDead(h) || !isfinite(speed)) return;
        tracks[h-1].speed=fmaxf(-16,fminf(16,speed));
        if (playingRecording(h)) applyRecording(h);
    }
    void skipPlayback(int h,float distance) override {
        if (!playingRecording(h) || !isfinite(distance)) return;
        tracks[h-1].skip(distance);
        applyRecording(h);
    }
    void stepVehicles(unsigned ms) {
        if (recordingPath[0]) recordings.service(*this,recordingPath);
        for (int i=0;i<Capacity;i++) {
            auto& t=tracks[i];
            if (!t.pending && !t.clip) continue;
            if (isCarDead(i+1)) { stopPlayback(i+1,false); continue; }
            if (!t.clip && !t.attach(recordings.find(t.pending))) continue;
            bool done=!cars[i].frozen && t.advance(ms);
            applyRecording(i+1);
            if (done) stopPlayback(i+1,false);
        }
        stepSpecialVehicles(ms);
        stepGenerators(ms);
        stepGarages(ms);
    }
    void forgetVehicle(int h) {
        detachCoach(h);
        pilots[h-1]={};
        for (auto& a:pilots) if (a.goal.car==h) {
            a={};
            cars[&a-pilots].scriptMotion=false;
        }
        stopPlayback(h,false);
        bays.release(h);
        bays.removed(h-1);
        for (unsigned i=0;i<generatorCount;i++) if (generators[i].vehicle==h) generators[i].vehicle=0;
    }
