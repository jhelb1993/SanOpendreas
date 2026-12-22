// CEntryExitManager. Keep only the entrance fields used by the SCM queries.
    struct Entrance {
        float pos[4],width,depth,exit[4];
        int on,off;
        char name[8];
        int area;
        uint16_t flags, source, initialFlags;
        bool locked;
    } entrances[512]{};
    unsigned entrancesUsed{};
    bool entriesDisabled{};
    uint16_t playerEntry{},outsideDoor{};
    bool doorLatch{};
    Entrance virtualExit{};
    // Direct ENEX records have no separate reverse trigger. Only expose
    // the temporary exit while inside the corresponding destination.
    const Entrance* activeExit() const {
        if (!outsideDoor || outsideDoor>entrancesUsed || !world::area()) return nullptr;
        const auto& e=entrances[outsideDoor-1];
        return e.area==world::area() && &entryDestination(e)==&e ? &virtualExit : nullptr;
    }
    pc_ped::State::Look playerLook{};
    void readEntrance(const char* line,const original_world& map) {
        if (entrancesUsed>=sizeof entrances/sizeof *entrances) return;
        char row[520]="enex\n";
        size_t len=strlen(line);
        if (len>=sizeof row-5) return;
        memcpy(row+5,line,len+1);
        enex_entry* parsed=nullptr;
        size_t n=0;
        if (enex_parse(row,len+5,map.instances,map.instance_count,&parsed,&n) && n && world::validArea(parsed->area)) {
            auto& e=entrances[entrancesUsed++];
            for (int i=0;i<4;i++) e.pos[i]=float(parsed->values[i]);
            e.width=float(parsed->values[4]);
            e.depth=float(parsed->values[5]);
            for (int i=0;i<4;i++) e.exit[i]=float(parsed->values[7+i]);
            e.on=parsed->on;
            e.off=parsed->off;
            memcpy(e.name,parsed->name,8);
            e.area=parsed->area;
            e.source=parsed->source_area;
            e.initialFlags=e.flags=uint16_t(parsed->flags);
            e.locked=false;
        }
        free(parsed);
    }
    uint16_t* lastEntry(int h) {
        if (mp_playing()) return nullptr;
        if (h==1) return &playerEntry;
        auto* s=pc_ped::scriptActor(h);
        return s ? &s->entrance : nullptr;
    }
    int nearestEntry(float x,float y,float radius) override { return closestDoor(x,y,radius); }
    int closestDoor(float x,float y,float radius) const {
        if (!isfinite(x+y+radius) || radius<0) return -1;
        float best=radius*radius;
        int found=-1;
        for (unsigned i=0;i<entrancesUsed;i++) {
            const auto& e=entrances[i];
            float dx=x-e.pos[0],dy=y-e.pos[1],d=dx*dx+dy*dy;
            if (d<=best) { best=d; found=i; }
        }
        return found;
    }
    void disableEntries(bool disabled) override { entriesDisabled=disabled; }
    void setDoorFlag(Entrance& e,int mask,bool enabled) {
        if (enabled) e.flags|=uint16_t(mask);
        else e.flags&=~uint16_t(mask);
        if (mask&0x4000) e.locked=!enabled;
    }
    void closestEntryFlag(float x,float y,float radius,int mask,bool enabled) override {
        int i=closestDoor(x,y,radius);
        if (i>=0) setDoorFlag(entrances[i],mask,enabled);
    }
    void namedEntryFlag(const char* name,int mask,bool enabled) override {
        if (!name || !*name) return;
        for (unsigned i=0;i<entrancesUsed;i++)
            if (!strncasecmp(entrances[i].name,name,8)) setDoorFlag(entrances[i],mask,enabled);
    }
    void switchEntryExit(const char* name,bool enabled) override {
        namedEntryFlag(name,0x4000,enabled);
    }
    void setGroupWarp(float x,float y,float radius,bool enabled) override {
        closestEntryFlag(x,y,radius,0x100,enabled);
    }
    void onMissionCleanup() override {
        endRemote();
        clearCutscene();
        entriesDisabled=false;
        for (unsigned i=0;i<entrancesUsed;i++) {
            auto& e=entrances[i];
            e.flags=e.initialFlags;
            e.locked=false;
        }
        // CMissionCleanup releases mission slots, preserving explicitly
        // retained actors, ambient traffic and the player's current vehicle.
        for (int h=2;h<pc_police::Officer+pc_police::Capacity;++h) {
            auto* actor=pc_ped::scriptActor(h);
            if (actor && actor->missionOwned) deleteChar(h);
        }
        for (int h=1;h<=Capacity;++h)
            if (cars[h-1].exists && cars[h-1].missionOwned) releaseCar(h);
        pc_ped::resetSpecials();
        bays.freeSprays=bays.noSprays=false;
        bays.cancel();
        for (int h=1;h<=Capacity;h++) stopPlayback(h,false);
        recordings.reset(*this);
        playerLook={};
    }
    // Same pairing rule as enex_pack. Several storefronts may share one interior.
    const Entrance& entryDestination(const Entrance& e) const {
        if (e.name[0]) for (unsigned i=0;i<entrancesUsed;i++) {
            const auto& other=entrances[i];
            if (other.source!=e.source && ((other.initialFlags^e.initialFlags)&4) &&
                !strncmp(other.name,e.name,8)) return other;
        }
        return e;
    }
    // CEntryExitManager::Update. The exterior slot identifies the correct
    // return point when several stores share one interior.
    const Entrance* returnDoor(const Entrance& e) const {
        if (!outsideDoor || outsideDoor>entrancesUsed || !e.source) return nullptr;
        const auto& outer=entrances[outsideDoor-1];
        return &entryDestination(outer)==&e ? &outer : nullptr;
    }
    enum DoorFlag : unsigned {
        AllowCar=32, AllowBike=64, DisableFoot=128, DisableExit=2048,
        Burglary=4096, Enabled=16384, Deleted=32768
    };
    bool openDoor(const Entrance& e,unsigned vehicle=0) const {
        if (entriesDisabled || e.source!=world::area() || (e.flags&(Deleted|DisableExit))) return false;
        if (vehicle ? !(e.flags&vehicle) : (e.flags&DisableFoot)) return false;
        if (returnDoor(e)) return true;
        if (e.locked) return false;
        if (!e.source && scene && e.on!=e.off) {
            const int h=scene->clock.hour;
            if (e.on<e.off ? h<e.on || h>=e.off : h<e.on && h>=e.off) return false;
        }
        return e.source || !(e.flags&Burglary) || (e.flags&Enabled) || pc_scm::rules().burglary;
    }
    void walkDoors() {
        const auto& p=player::g;
        const auto& car=current();
        if (!scene || entriesDisabled || !playerControlOn() || car.stage!=Stage::Free ||
            !p.health || player::isDown() || (car.occupied ? car.doorSeat!=0 :
            player::inAir() || player::isSwimming() || player::isClimbing())) return;
        const unsigned vehicle=!car.occupied ? 0u : modelFor(car.type).bike() ? AllowBike : AllowCar;
        int chosen=-1;
        float best=1e9f;
        for (unsigned i=0;i<entrancesUsed;i++) {
            const auto& e=entrances[i];
            if (e.source!=world::area() || fabsf(p.z-e.pos[2])>=1.f) continue;
            float dx=p.x-e.pos[0],dy=p.y-e.pos[1],d=dx*dx+dy*dy;
            if (d>25 || d>=best || !openDoor(e,vehicle)) continue;
            float c=cosf(e.pos[3]),s=sinf(e.pos[3]);
            if (fabsf(dx*c+dy*s)>.5f*e.width || fabsf(dy*c-dx*s)>.5f*e.depth) continue;
            const auto& target=entryDestination(e);
            if (&target==&e && target.area==e.source) continue;
            chosen=int(i);
            best=d;
        }
        if (chosen<0) {
            const auto* exit=activeExit();
            if (exit && fabsf(p.z-exit->pos[2])<1 && fabsf(p.x-exit->pos[0])<1 &&
                fabsf(p.y-exit->pos[1])<1) {
                if (!doorLatch) {
                    doorLatch=true;
                    transferEntry(1,outsideDoor-1,*exit,true);
                }
                return;
            }
            doorLatch=false;
            return;
        }
        if (doorLatch) return;
        const auto& e=entrances[chosen];
        const auto* back=returnDoor(e);
        const auto& target=back ? *back : entryDestination(e);
        doorLatch=true;
        transferEntry(1,chosen,target,true);
    }
    void useEntry(int h,float x,float y,float radius) override {
        auto* index=lastEntry(h);
        int found=closestDoor(x,y,radius);
        // 08AD records a scripted transition, even through a locked entrance.
        if (!index || found<0) return;
        const auto& e=entrances[found];
        const auto* back=h==1 ? returnDoor(e) : nullptr;
        transferEntry(h,found,back ? *back : entryDestination(e),false);
    }
    void transferEntry(int h,int found,const Entrance& target,bool walk) {
        auto* index=lastEntry(h);
        if (!index) return;
        *index=found+1;
        const auto& e=entrances[found];
        const int source=getArea();
        if (h==1) {
            if (!target.area) outsideDoor=0;
            else if (!source) {
                outsideDoor=*index;
                if (&e==&target) {
                    virtualExit={};
                    virtualExit.source=target.area;
                    memcpy(virtualExit.pos,target.exit,sizeof target.exit);
                    memcpy(virtualExit.exit,e.pos,3*sizeof(float));
                    virtualExit.exit[3]=e.pos[3]*Deg+180.f;
                }
            }
        }
        setCharArea(h,target.area);
        if (walk) {
            setPlayerHeading(target.exit[3]);
            if (current().occupied) {
                carArea(selected+1,target.area);
                setCarExact(selected+1,target.exit[0],target.exit[1],
                            target.exit[2]+modelFor(current().type).rideHeight);
            } else setPlayerPos(target.exit[0],target.exit[1],target.exit[2]);
        }
        if (h!=1 || source==target.area) return;
        if (target.area && ((e.flags&0x200) || !((e.flags|target.flags)&0x100))) return;
        // CPedGroupMembership. Transfer only live followers from the source area.
        const auto& g=player::g;
        const float c=cosf(g.heading),s=sinf(g.heading);
        int slot=0;
        for (int actor:pc_scm::runtime().groups().entries[0].members) {
            auto* member=pc_ped::scriptActor(actor);
            if (!member || member->area!=source || member->car || isCharDead(actor)) continue;
            const float side=(slot&1) ? -.8f : .8f,back=.8f*(1+slot/2);
            setCharPos(actor,g.x+c*side+s*back,g.y+s*side-c*back,g.z);
            member->area=target.area;
            member->entrance=target.area ? *index : 0;
            member->heading=g.heading;
            ++slot;
        }
    }
    void usedEntry(int h,char* name,float* pos) override {
        auto* index=lastEntry(h);
        if (!index || !*index || *index>entrancesUsed) return;
        const auto& e=entrances[*index-1];
        memcpy(name,e.name,sizeof e.name);
        memcpy(pos,e.pos,sizeof e.pos);
    }
    bool charWaitingCollision(int h) override {
        if (h==1) return !pc_scm::rules().skipPlayerCollisionLoad && col::nearPending();
        const auto* p=pc_ped::lookup(h);
        return p && !p->skipCollision && world::visibleInArea(p->area,world::area()) && col::nearPending();
    }
    bool prone(int h) override {
        if (h==1) return pc_fight::recovering() || isCharDead(h);
        const auto* p=pc_ped::lookup(h);
        return p && (p->prone() || p->motion==pc_ped::Down || !p->health);
    }
    bool contactEnabled(scm::Parent kind,int h) override {
        if (kind==scm::Parent::Car)
            return doesCarExist(h) && !cars[h-1].noCollision && cars[h-1].inArea(world::area());
        if (!doesCharExist(h) || !world::visibleInArea(charArea(h),world::area())) return false;
        const auto* combat=h==1 ? &pc_scm::rules().playerCombat : actorCombat(h);
        return !combat || !combat->noCollision;
    }
    bool charTouchingCar(int h,int car) override {
        float foot[3];
        scm::ObjectPose pose{};
        if (!contactEnabled(scm::Parent::Char,h) || !contactEnabled(scm::Parent::Car,car) ||
            charInAnyCar(h) || !getCharPos(h,foot[0],foot[1],foot[2]) || !carPose(car,pose)) return false;
        const auto& b=modelFor(cars[car-1].type).body;
        float box[6];
        for (int i=0;i<3;i++) { box[i]=b.lower[i]; box[i+3]=b.upper[i]; }
        return contacts::capsuleBox(foot,prone(h),pose.pos,pose.basis,box,.36f);
    }
    bool underCar(float x,float y,float z) override {
        for (int h=1;h<=Capacity;h++) {
            if (!contactEnabled(scm::Parent::Car,h)) continue;
            scm::ObjectPose pose{};
            if (!carPose(h,pose)) continue;
            const auto& b=modelFor(cars[h-1].type).body;
            float bottom=pose.pos[2];
            for (int i=0;i<3;i++)
                bottom+=pose.basis[i][2]*(pose.basis[i][2]>=0 ? b.lower[i] : b.upper[i]);
            if (z>pose.pos[2] || bottom>z+.8f) continue;
            const float foot[]={x,y,z};
            float box[6];
            for (int i=0;i<3;i++) { box[i]=b.lower[i]; box[i+3]=b.upper[i]; }
            if (contacts::capsuleBox(foot,true,pose.pos,pose.basis,box,.15f)) return true;
        }
        return false;
    }
    bool charEnteringCar(int h) override {
        if (h!=1) return !mp_playing() && pc_ped::entryVehicle(h)!=0;
        const auto stage=current().stage;
        return stage==Stage::Approach || stage==Stage::Open || stage==Stage::Pull ||
               stage==Stage::Enter || stage==Stage::Shut;
    }
    int carUsing(int h) override {
        int car=Host::carUsing(h);
        if (mp_playing() || car || !doesCharExist(h) || isCharDead(h)) return car;
        car=h==1 ? (charEnteringCar(h) ? selected+1 : 0) : pc_ped::entryVehicle(h);
        return isCarDead(car) ? 0 : car;
    }
    void taskLeaveNow(int h,int car) override {
        if (mp_playing() || !doesCarExist(car) || !charInCar(h,car)) return;
        if (h==1) {
            auto& c=cars[car-1];
            c.occupied=false;
            c.stage=Stage::Free;
            c.shuffleTicks=0;
            c.entryDoor()=0;
            pc_walk_resume(c.x,c.y,c.z);
        } else if (auto* patrol=pc_police::officer(h)) patrol->leave();
        else { pc_ped::cancel(h); pc_ped::dismount(h); }
    }
    void leaveAtSeat(int h,int car) override {
        if (mp_playing() || !doesCarExist(car) || !charInCar(h,car)) return;
        const auto* s=pc_ped::lookup(h);
        if (h!=1 && !s) return;
        const auto& p=player::g;
        const float x=h==1 ? p.x : s->x,y=h==1 ? p.y : s->y,z=h==1 ? p.z : s->z;
        taskLeaveNow(h,car);
        if (h==1) pc_walk_resume(x,y,z);
        else setCharPos(h,x,y,z);
    }
    void taskStand(int h,int ms) override {
        if (mp_playing() || !doesCharExist(h) || charInAnyCar(h)) return;
        if (h==1) { player::g.speed=0; return; }
        if (auto* p=pc_ped::scriptActor(h)) {
            if (ms) pc_ped::walkOrder(h,0x05BA,p->x,p->y,p->z,0,ms);
            else pc_ped::cancel(h);
            p->speed=0;
        }
    }
    void actorPolicy(int h,int op,bool on) override {
        if (op!=0x0350 || mp_playing()) return;
        if (auto* p=pc_ped::scriptActor(h)) p->holdPosition=on;
    }
    void retireActor(int h) override {
        if (mp_playing()) return;
        const auto* s=pc_ped::lookup(h);
        if (!s) return;
        if (s->area!=world::area() || hypotf(s->x-player::g.x,s->y-player::g.y)>90) deleteChar(h);
        else releaseChar(h);
    }
    int charEvent(int h) override {
        const auto* s=pc_ped::lookup(h);
        return s ? s->event.current(s->motion) : -1;
    }
    void lookDirection(int h,float dx,float dy,float dz) override {
        if (mp_playing() || !isfinite(dx+dy+dz)) return;
        auto* p=pc_ped::scriptActor(h);
        if (!p && h!=1) return;
        auto& look=h==1 ? playerLook : p->look;
        float d=hypotf(dx,dy);
        float yaw=d>0 ? remainderf(atan2f(-dx,dy)-getCharHeading(h)/Deg,6.2831853f) : 0;
        look.yaw=fmaxf(-1.22f,fminf(1.22f,yaw));
        look.pitch=fmaxf(-.7f,fminf(.7f,atan2f(dz,d)));
    }
    void stopFacialTalk(int h) override {
        if (!mp_playing() && doesCharExist(h) && mp_game::animationCommand(h,0x062e,nullptr,0x0967)==1)
            mp_game::stopScriptPose(h);
    }

    void taskPathRadius(int h,float x,float y,float z,int mode,int ms,float radius) override {
        if (!mp_playing()) pc_ped::moveOrder(h,0x0A2E,0,x,y,z,mode,ms,radius);
    }
    void taskOffset(int h,int target,int ms,float radius,float angle) override {
        if (!mp_playing() && doesCharExist(target))
            pc_ped::moveOrder(h,0x06A8,target,0,0,0,4,ms,radius,angle);
    }
    void taskStay(int h,bool on) override {
        if (!mp_playing()) pc_ped::stay(h,on);
    }
    void taskWander(int h) override {
        if (!mp_playing()) pc_ped::moveOrder(h,0x05DE,0,0,0,0,4,-1,0);
    }
    void threatScanner(int h,bool foot,bool car,bool scripted) override {
        if (!mp_playing()) pc_ped::scanner(h,(!foot) | (!car<<1) | (!scripted<<2));
    }
    void leaveAndFlee(int h,int car,float x,float y,float z) override {
        if (!mp_playing() && isfinite(x+y+z) && doesCarExist(car) && charInCar(h,car)) pc_ped::leaveFlee(h,x,y,z);
    }
    void taskEscape(int h,int op,int target,float x,float y,float z,float radius,int ms,float,bool,int,int) override {
        if (mp_playing() || ((op==0x05DB || op==0x0751) && !doesCharExist(target))) return;
        pc_ped::moveOrder(h,op,target,x,y,z,6,ms,radius);
    }
    bool socialReady(int h) override {
        return doesCharExist(h) && !isCharDead(h) && !charInAnyCar(h) && !recoveryTask(h);
    }
    void stopSocialClip(int h,int op) override {
        if (!mp_playing() && doesCharExist(h) && mp_game::animationCommand(h,0x062e,nullptr,op)==1)
            mp_game::stopScriptPose(h);
    }
    int driveVehicle(int actor,int car,int model) override {
        if (car<=0) car=carUsing(actor);
        if (mp_playing() || isCarDead(car) || driverOf(car)!=actor) return 0;
        return model<=0 || modelFor(cars[car-1].type).ide.id==model ? car : 0;
    }
    void taskDrive(int actor,int car,float x,float y,float z,float speed) override {
        driveTo(actor,car,x,y,z,speed,scm::DriveMode::Normal,-1,-1);
    }
    void taskDriveWander(int actor,int car,float speed,int style) override {
        car=driveVehicle(actor,car,-1);
        if (!car || actor<=1 || !isfinite(speed)) return;
        carMission(actor,car,0,1,speed,style);
        if (cars[car-1].order.driver==actor) cars[car-1].order.opcode=0x05D2;
    }
