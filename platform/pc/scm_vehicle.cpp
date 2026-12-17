#include "platform/pc/police.h"
#include "platform/pc/radar.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/car.h"
#include "game/player.h"
#include "game/collision.h"
#include "game/zones.h"
#include "platform/pc/population.h"
#include "game/hospitals.h"
#include "game/scm_vm.h"
#include "platform/pc/scm.h"
#include "game/weather.h"
#include "mem/mem.h"
#include <math.h>
#include <GL/gl.h>
#include <stddef.h>

namespace pc_car {
namespace {
constexpr float Deg=57.2957795f;
static_assert(Capacity==scm::Host::CarSlots);
struct VehicleHost final : scm::Host {
    int actorType(int h) override { return pc_ped::actorType(h); }
    int gangZoneIndex(const char* key) override {
        int16_t bounds[4];
        return zones::findInfo(key,bounds);
    }
    peddata::Zone* gangZones(int& count) override { return pc_pop::zonesTable(count); }
    int cityAt(float x,float y,float z) override { return zones::cityAt(x,y,z); }
    bool inZone(const char* key,float x,float y,float z,bool info) override {
        return zones::contains(key,x,y,z,info);
    }
    void zoneName(float x,float y,float z,bool info,char out[8]) override {
        zones::scriptName(x,y,z,info,out);
    }
    // The pedestrian tick already reads live zone and clock values.
    void refreshPopulation(bool reset) override { if (reset) pc_pop::resetZones(); }
    int populationZone(float x,float y) override { return pc_pop::typeAt(x,y); }
    peddata::Zone* scriptZone(const char* key) override { return pc_pop::scriptZone(key); }
    scm::ScriptRadar radar;
    using Radar=scm::ScriptRadar;
    Radar* scriptRadar() override { return &radar; }
    bool doesBlipExist(int h) override { return radar.get(h)!=nullptr; }
    void removeBlip(int h) override;
    void detach(Radar::Target kind,int h);
    int addBlipForCoord(float x,float y,float z,int sprite) override {
        if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return 0;
        return radar.add(Radar::Coord,sprite>0 && sprite<=64 ? sprite : 0,x,y,z,0);
    }
    int addBlipForCar(int h) override {
        float x=0,y=0,z=0;
        return getCarPos(h,x,y,z) ? radar.add(Radar::Car,h,x,y,z,0) : 0;
    }
    int addBlipForChar(int h) override {
        float x=0,y=0,z=0;
        return getCharPos(h,x,y,z) ? radar.add(Radar::Char,h,x,y,z,0) : 0;
    }
    void trackBlips() {
        for (auto& m:radar.slots) {
            if (m.target!=Radar::Car && m.target!=Radar::Char) continue;
            float x=0,y=0,z=0;
            bool found=m.target==Radar::Car ? getCarPos(m.handle,x,y,z) : getCharPos(m.handle,x,y,z);
            if (!found) { detach(m.target,m.handle); continue; }
            if (x!=m.x || y!=m.y || z!=m.z) {
                m.x=x; m.y=y; m.z=z;
                ++radar.version;
            }
        }
    }
    void* allocBytes(size_t n) override { return mem::alloc(n,mem::TAG_WORLD); }
    void freeBytes(void* p) override { mem::free(p); }
    int typeFor(int id) {
        for (int i=0;i<ModelCount;i++) if (id>0 && modelFor(i).ide.id==id) return i;
        return -1;
    }
    bool modelResident(int id) override { return typeFor(id)>=0; }
    int createCar(int id,float x,float y,float z) override {
        int type=typeFor(id);
        if (type<0 || !isfinite(x+y+z)) return 0;
        for (int i=0;i<Capacity;i++) if (!cars[i].exists) {
            resetDamage(i);
            cars[i]={};
            cars[i].exists=true;
            cars[i].type=type;
            setCarPos(i+1,x,y,z);
            return i+1;
        }
        return 0;
    }
    bool doesCarExist(int h) override { return h>0 && h<=Capacity && cars[h-1].exists; }
    bool isCarDead(int h) override { return !doesCarExist(h) || !cars[h-1].health; }
    float carMass(int h) override {
        return doesCarExist(h) ? modelFor(cars[h-1].type).handling.mass : 0.f;
    }
    void setCarHeavy(int h,bool on) override {
        if (doesCarExist(h)) cars[h-1].heavy=on;
    }
    void setCarCollision(int h,bool on) override {
        if (!doesCarExist(h)) return;
        auto& car=cars[h-1];
        car.noCollision=!on;
        if (!on) {
            car.contacts=car.sliding=car.spinning=car.locked=0;
            car.supported=false;
        } else if (!car.occupied && !car.traffic && (magnitude(car)>0 || car.vertical))
            car.coast=70;
    }
    int getCarHealth(int h) override { return doesCarExist(h) ? cars[h-1].health : 0; }
    void setCarHealth(int h,int hp) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        c.health=hp>0 ? hp : 0;
        if (c.health>=250) c.burnTicks=c.wreckTicks=0;
        if (!c.health) c.speed=0;
    }
    void setCarRules(int h,uint16_t mask,uint16_t value) override {
        if (doesCarExist(h)) cars[h-1].rules=(cars[h-1].rules&~mask)|(value&mask);
    }
    void setTyreBurst(int h,int tyre,bool burst) override {
        if (!doesCarExist(h)) return;
        auto& c=cars[h-1];
        auto mask=scm::tyreMask(tyre);
        if (!burst) c.burst&=~mask;
        else if (!(c.rules&scm::EntityRules::ProtectTyres)) c.burst|=mask;
    }
    bool tyreBurst(int h,int tyre) override {
        return doesCarExist(h) && (cars[h-1].burst&scm::tyreMask(tyre));
    }
    void setDoorRatio(int h,int i,float ratio) override {
        if (doesCarExist(h)) setDoor(cars[h-1],i,ratio);
    }
    scm::DoorInfo carDoorInfo(int h,int i) override {
        if (!doesCarExist(h) || unsigned(i)>=6) return {};
        const auto& c=cars[h-1];
        bool missing=c.missing&Doors[i];
        return {missing ? 0.f : c.doors[i],bool(c.damaged&Doors[i]),missing};
    }
    void changeCarPart(int h,bool panel,int i,scm::PartAction action,bool debris) override {
        if (!doesCarExist(h) || unsigned(i)>=(panel ? 7u : 6u)) return;
        auto& c=cars[h-1];
        unsigned bit=panel ? Panels[i] : Doors[i];
        if (action==scm::PartAction::Repair) {
            c.dent(bit)=0;
            c.damaged&=~bit;
            c.missing&=~bit;
        } else {
            if ((c.rules&scm::EntityRules::HideDamage) || (c.missing&bit)) return;
            if (action==scm::PartAction::Damage) { c.damaged|=bit; return; }
            if (debris) detachPart(c,bit);
            c.missing|=bit;
            c.damaged|=bit;
        }
        if (!panel) { c.doors[i]=0; c.freeDoors&=~(1u<<i); }
    }
    void controlDoor(int h,int i,int state,float ratio) override {
        if (!doesCarExist(h) || unsigned(i)>=6 || unsigned(state)>4 || !isfinite(ratio)) return;
        using Action=scm::PartAction;
        if (state==4) { changeCarPart(h,false,i,Action::Remove,false); return; }
        auto& c=cars[h-1];
        if ((c.missing&Doors[i]) || state<2) changeCarPart(h,false,i,Action::Repair,false);
        if (state>=2) changeCarPart(h,false,i,Action::Damage,false);
        setDoor(c,i,ratio);
        c.freeDoors=(c.freeDoors&~(1u<<i))|((state&1)<<i);
    }
    bool carVisiblyDamaged(int h) override { return doesCarExist(h) && cars[h-1].damaged; }
    void fixCar(int h) override { if (doesCarExist(h)) repair(cars[h-1]); }
    void deleteCar(int h) override {
        if (doesCarExist(h) && (!cars[h-1].occupied || exitCar())) {
            detach(Radar::Car,h);
            cars[h-1]={};
        }
    }
    bool getCarPos(int h,float& x,float& y,float& z) override {
        if (!doesCarExist(h)) return false;
        const auto& car=cars[h-1];
        x=car.x; y=car.y; z=car.z;
        return true;
    }
    void setCarPos(int h,float x,float y,float z) override {
        if (!doesCarExist(h) || !isfinite(x+y+z)) return;
        auto& car=cars[h-1];
        car.x=x; car.y=y; car.z=z;
        car.vertical=car.pitchRate=car.rollRate=0;
        car.contacts=0;
        car.supported=false;
        car.balanceZ=car.balanceTicks=0;
        car.groundZ=z;
    }
    float getCarHeading(int h) override {
        return doesCarExist(h) ? fmodf(cars[h-1].heading*Deg+360,360) : 0;
    }
    void setCarHeading(int h,float degrees) override {
        if (doesCarExist(h) && isfinite(degrees)) cars[h-1].heading=remainderf(degrees,360)/Deg;
    }
    bool isCarUpsideDown(int h) override {
        return doesCarExist(h) && cars[h-1].upZ()<-.5f;
    }
    bool allWheelsDown(int h) override { return !isCarDead(h) && cars[h-1].contacts==15; }
    bool carAirborne(int h) override {
        if (!doesCarExist(h) || !col::available()) return false;
        const auto& c=cars[h-1];
        if (c.contacts || c.supported || (!c.occupied && !c.coast && !c.vertical)) return false;
        col::Hit ground;
        return !col::groundAt(c.x,c.y,c.z,c.z-modelFor(c.type).rideHeight-.45f,ground);
    }
    float getCarSpeed(int h) override {
        return doesCarExist(h) ? hypotf(magnitude(cars[h-1]),cars[h-1].vertical) : 0;
    }
    scm::CarMods* carMods(int h) override {
        return doesCarExist(h) ? &cars[h-1].mods : nullptr;
    }
    void setCarEngineOn(int h,bool on) override {
        if (!doesCarExist(h)) return;
        auto& car=cars[h-1];
        if (on && (car.mods.engineBroken || !car.health)) return;
        // 081D already holds the motor off until the damage is cleared.
        if (!car.mods.engineBroken)
            car.ignition=on ? Car::Ignition::On : Car::Ignition::Off;
        if (!car.engineOn()) car.engineRatio=car.power=0;
    }
    void setCarTraction(int h,float factor) override {
        // 0423 affects AI control only, as in veh::setAITraction.
        if (doesCarExist(h)) cars[h-1].aiTraction=factor;
    }
    void setCarForwardSpeed(int h,float v) override {
        if (!isCarDead(h) && isfinite(v)) {
            auto& car=cars[h-1];
            // Match veh::setForwardSpeed. SCM replaces the velocity along
            // the forward axis even when the tyres are currently sliding.
            v=fmaxf(-250.f,fminf(250.f,v));
            car.speed=v*cosf(car.pitch);
            car.vertical=v*sinf(car.pitch);
            car.lateral=0;
        }
    }
    void carVelocity(int h,float (&v)[3]) override {
        if (!doesCarExist(h)) { v[0]=v[1]=v[2]=0; return; }
        const auto& car=cars[h-1];
        v[0]=vx(car); v[1]=vy(car); v[2]=car.vertical;
    }
    scm::VehicleInfo carInfo(int h) override {
        scm::VehicleInfo info{};
        if (doesCarExist(h)) {
            const auto& car=cars[h-1];
            const auto& model=modelFor(car.type);
            info.burning=burning(car);
            info.model=model.ide.id;
            const float horizontal=cosf(car.pitch);
            info.forwardX=-sinf(car.heading)*horizontal;
            info.forwardY=cosf(car.heading)*horizontal;
            info.upZ=cosf(car.roll)*horizontal;
            info.modelFlags=model.handling.model_flags;
            info.handlingFlags=model.handling.handling_flags;
        }
        return info;
    }
    int getPlayerCarHandle() override { return current().occupied ? selected+1 : 0; }
    bool isPlayerInAnyCar() override { return current().occupied; }
    bool isPlayerInCar(int h) override { return h>0 && getPlayerCarHandle()==h; }
    pc_world_view* scene=nullptr;
    void getTimeOfDay(int& h,int& m) override {
        h=scene->clock.hour;
        m=scene->clock.minute;
    }
    void setTimeOfDay(int h,int m) override {
        scene->clock.hour=(h%24+24)%24;
        scene->clock.minute=(m%60+60)%60;
        scene->clock_fraction=0;
    }
    int daysPassed=0;
    int getIntStat(int id) override { return id==134 ? daysPassed : Host::getIntStat(id); }
    void setIntStat(int id,int value) override {
        if (id==134) daysPassed=value;
        else Host::setIntStat(id,value);
    }
    void advanceDay() override { sa_clock_next_day(&scene->clock); }
    void readClock(scm::ClockSnapshot& c) override {
        getTimeOfDay(c.hour,c.minute);
        c.second=int(scene->clock_fraction*60);
        c.day=scene->clock.day;
        c.month=scene->clock.month;
        c.weekday=scene->clock.weekday;
    }
    void restoreClock(const scm::ClockSnapshot& c) override {
        setTimeOfDay(c.hour,c.minute);
        scene->clock_fraction=c.second/60.f;
        scene->clock.day=c.day;
        scene->clock.month=c.month;
        scene->clock.weekday=c.weekday;
    }
    void forceWeather(int id,bool now) override {
        if (id<0 || id>=weather::NUM_WEATHERS) return;
        if (now) weather::forceWeatherNow(weather::Type(id));
        else weather::forceWeather(weather::Type(id));
    }
    void releaseWeather() override { weather::releaseWeather(); }
    void appropriateWeather() override { weather::setToAppropriateTypeNow(player::g.x,player::g.y); }
    bool emergencyVehicle(int h) override {
        return doesCarExist(h) && (pc_police::driver(h) ||
            scm::TrafficRules::emergencyModel(modelFor(cars[h-1].type).ide.id));
    }
    unsigned clockMs=0,quietMs=0,ticks=0,remainder=0;
    unsigned chaos=0,dispatchGrace=0;
    unsigned deathMs=0;
    scm::RestartPoint destination{};
    void crime(int points);
    void syncStars();
    bool arrested(int h) override { return h==1 && pc_police::detained; }
    int createChar(int type,int model,float x,float y,float z) override {
        using namespace pc_police;
        return ready && type==6 && model==pc_police::Model ? create(x,y,z) : 0;
    }
    int passengerCar(int h) override {
        auto* patrol=pc_police::officer(h);
        return patrol ? patrol->unit : 0;
    }
    int driverOf(int h) override {
        int actor=pc_police::driver(h);
        return actor ? actor : Host::driverOf(h);
    }
    void taskEnterDriver(int actor,int h,int,bool) override {
        if (auto* patrol=pc_police::officer(actor); patrol && doesCarExist(h)) pc_police::assign(*patrol,h);
    }
    void taskLeaveCar(int actor,int h) override {
        if (auto* patrol=pc_police::officer(actor); patrol && h==patrol->unit) patrol->leave();
    }
    void taskApproach(int actor,int op,int target,int,float) override {
        if (auto* patrol=pc_police::officer(actor); patrol && op==0x06e4 && target==1) {
            patrol->chasing=true;
            patrol->hold={};
        }
    }
    void setCruiseSpeed(int h,float speed) override {
        if (doesCarExist(h)) cars[h-1].cruise=fmaxf(0,fminf(speed,40));
    }
    void setDrivingStyle(int h,int style) override {
        if (doesCarExist(h)) cars[h-1].style=style;
    }
    void carMission(int,int h,int,int mission,float,int) override {
        if (doesCarExist(h)) cars[h-1].mission=mission;
    }
    int wantedLevel() override { return player::g.wantedLevel; }
    void setWanted(int level,bool noDrop) override;
    void setCharMoney(int h,int amount) override {
        if (h==1) player::g.money=amount;
        else pc_ped::setCash(h,amount);
    }
    int getMoney() override { return player::g.money; }
    void addMoney(int delta) override {
        int64_t amount=int64_t(player::g.money)+delta;
        player::g.money=amount>99999999 ? 99999999 : amount< -9999999 ? -9999999 : int(amount);
    }
    static int points(float value) {
        return value>=float(INT32_MAX) ? INT32_MAX : int(value);
    }
    int getPlayerHealth() override { return points(player::g.health); }
    void increasePlayerLimit(bool armour,int amount) override {
        auto& p=player::g;
        float& limit=armour ? p.maxArmour : p.maxHealth;
        limit=fmaxf(armour ? 0.f : 1.f,limit+amount);
        (armour ? p.armour : p.health)=limit;
    }
    int playerMaxArmour() override { return points(player::g.maxArmour); }
    int charArmour(int actor) override {
        if (actor==1) return points(player::g.armour);
        auto* ped=pc_ped::lookup(actor);
        return ped ? ped->armour : 0;
    }
    void addArmour(int actor,int amount) override {
        auto& p=player::g;
        if (actor==1) p.armour=fmaxf(0,fminf(p.maxArmour,p.armour+amount));
        else pc_ped::addArmour(actor,amount);
    }
    void setPlayerHealth(int hp) override {
        bool hit=hp<getPlayerHealth();
        player::g.health=fmaxf(0,fminf(hp,player::g.maxHealth));
        if (hit) pc_ped::playerHit();
    }
    void setMaxHealth(int actor,int hp) override {
        if (actor!=1) return pc_ped::setMaxHealth(actor,hp);
        if (hp<=0) return;
        player::g.maxHealth=hp;
        player::g.health=fminf(player::g.health,player::g.maxHealth);
    }
    bool doesCharExist(int h) override { return h==1 || pc_ped::lookup(h); }
    bool isPlayerDead() override { return getPlayerHealth()<=0; }
    int getCharHealth(int h) override {
        if (h==1) return getPlayerHealth();
        auto* p=pc_ped::lookup(h);
        return p ? p->health : 0;
    }
    bool isCharDead(int h) override { return getCharHealth(h)<=0; }
    void setCharHealth(int h,int hp) override {
        if (h==1) setPlayerHealth(hp);
        else pc_ped::setHealth(h,hp);
    }
    void setCharRules(int h,uint16_t mask,uint16_t bits) override {
        pc_ped::setRules(h,mask,bits);
    }
    // PCDRIVE's only NPC damage events are player melee hits. Independent
    // SCM programs have no implied attacker for DAMAGE_CHAR.
    bool localEvents=false;
    void damageChar(int h,int amount,bool armour) override {
        const auto* actor=pc_ped::lookup(h);
        if (h!=1 && !actor) return;
        const auto rules=h==1 ? pc_scm::rules().player : scm::EntityRules{actor->rules};
        if (!rules.allows(localEvents ? scm::EntityRules::Melee : 0,localEvents && h!=1)) return;
        int before=getCharHealth(h);
        Host::damageChar(h,amount,armour);
        if (h!=1 && getCharHealth(h)<before) {
            crime(pc_police::officer(h) ? 45 : isCharDead(h) ? 25 : 5);
            pc_ped::alertGang(h);
        }
    }
    void taskFlee(int h,int source,float,int ms) override {
        if (source==1) pc_ped::respond(h,false,ms);
    }
    void taskKillChar(int h,int target) override {
        if (target==1) pc_ped::respond(h,true,0);
    }
    bool getCharPos(int h,float& x,float& y,float& z) override {
        if (auto* p=pc_ped::lookup(h)) { x=p->x; y=p->y; z=p->z; return true; }
        return Host::getCharPos(h,x,y,z);
    }
    int charModel(int h) override {
        auto* p=pc_ped::lookup(h);
        return p ? p->model : Host::charModel(h);
    }
    float charSpeed(int h) override {
        if (auto* p=pc_ped::lookup(h)) return p->speed;
        return h==1 ? player::g.speed : 0;
    }
    float getPlayerHeading() override { return fmodf(360+player::g.heading*Deg,360); }
    float getCharHeading(int h) override {
        auto* p=pc_ped::lookup(h);
        return p ? fmodf(360+p->heading*Deg,360) : Host::getCharHeading(h);
    }
    void getPlayerPos(float& x,float& y,float& z) override {
        if (current().occupied && getCarPos(selected+1,x,y,z)) return;
        x=player::g.x; y=player::g.y; z=player::g.z;
    }
};
VehicleHost host;
scm::Vm vm;
constexpr uint8_t patrolGlobal(int i) { return uint8_t(72+4*i); }
constexpr uint8_t Objective=patrolGlobal(pc_police::Capacity);

// Script handles are slot indices. Clear references before a slot can be reused.
void VehicleHost::removeBlip(int h) {
    if (!radar.get(h)) return;
    radar.remove(h);
    for (int g=72;g<=Objective;g+=4) if (vm.globalInt(g)==h) vm.setGlobalInt(g,0);
}
void VehicleHost::detach(Radar::Target kind,int h) {
    radar.detach(kind,h);
    if (scene) for (int g=72;g<Objective;g+=4)
        if (!radar.get(vm.globalInt(g))) vm.setGlobalInt(g,0);
}

// CWanted::ReportCrimeNow and UpdateWantedLevel. Direct SCM overrides
// use the level presets, ordinary offences accumulate independently.
void VehicleHost::syncStars() {
    constexpr unsigned threshold[]={50,180,550,1200,2400,4600};
    constexpr unsigned limit[]={0,115,365,875,1800,3500,6900};
    unsigned max=limit[vm.rules().maxWanted];
    if (chaos>max) chaos=max;
    int level=0;
    while (level<6 && chaos>=threshold[level]) ++level;
    player::g.wantedLevel=level;
}
void VehicleHost::crime(int points) {
    int amount=int(points*vm.rules().wanted+.5f);
    if (amount<=0) return;
    const bool first=!wantedLevel();
    chaos+=amount;
    quietMs=0;
    syncStars();
    if (first && wantedLevel()) dispatchGrace=15000;
}
void VehicleHost::setWanted(int level,bool noDrop) {
    if (noDrop && level<=wantedLevel()) return;
    constexpr unsigned preset[]={0,70,200,570,1220,2420,4620};
    dispatchGrace=0;
    chaos=preset[level<0 ? 0 : level>6 ? 6 : level];
    quietMs=0;
    syncStars();
}

// A resident free-roam SCM thread. Inputs are stored in globals 0..16,
// results in 20..68, patrol and objective blips from 72 onward. Keep MAIN disabled until its other host services exist.
constexpr uint8_t G=scm::PARAM_GLOBAL_VAR;
constexpr uint8_t I=scm::PARAM_INT8;
constexpr uint8_t L=scm::PARAM_LOCAL_VAR;
// Negative SCM labels are relative to the start of each event thread.
constexpr uint8_t label(unsigned offset) { return uint8_t(0u-offset); }
struct Hit {
    uint8_t check[28],fatal[35],alive[20],flee[17];
};
struct TraceProgram {
    uint8_t car[22],foot[22],remove[7];
    // REMOVE_BLIP, ADD_BLIP_FOR_CAR/CHAR, CHANGE_BLIP_COLOUR.
    constexpr TraceProgram(int slot) :
        car{0x64,1,G,patrolGlobal(slot),0, 0x86,1,L,0,0,G,patrolGlobal(slot),0,
            0x65,1,G,patrolGlobal(slot),0,I,2, 0x4e,0},
        foot{0x64,1,G,patrolGlobal(slot),0, 0x87,1,L,0,0,G,patrolGlobal(slot),0,
             0x65,1,G,patrolGlobal(slot),0,I,0, 0x4e,0},
        remove{0x64,1,G,patrolGlobal(slot),0, 0x4e,0} {}
};
struct Program {
    uint8_t drive[113],wallet[10];
    Hit hit;
    uint8_t counter[11],collect[23],remove[7];
    uint8_t patrol[72],foot[28],exit[17],bust[30],death[30];
    TraceProgram traces[pc_police::Capacity];
    uint8_t coord[21],sprite[24],removeObjective[7];
};
constexpr Program program={{
    0x15,9, // SET_WEATHER_TO_APPROPRIATE_TYPE_NOW at the actual player spawn
    0xf0,1,I,6, // SET_MAX_WANTED_LEVEL
    0xa5,0, G,0,0, G,4,0, G,8,0, G,12,0, G,20,0, // CREATE_CAR
    0x75,1, G,20,0, G,16,0,                       // SET_CAR_HEADING
    0x41,4, G,20,0, G,24,0,                       // GET_CAR_MODEL
    0xaa,0, G,20,0, G,28,0, G,32,0, G,36,0,       // GET_CAR_COORDINATES
    0x74,1, G,20,0, G,40,0,                       // GET_CAR_HEADING
    0xe3,2, G,20,0, G,44,0,                       // GET_CAR_SPEED
    0xc0,3, scm::PARAM_INT8,1, G,48,0,             // STORE_CAR_CHAR_IS_IN_NO_SAVE
    0x27,2, G,20,0, G,52,0,                       // GET_CAR_HEALTH
    0xa2,6, G,20,0, G,56,0, G,60,0, G,64,0,       // GET_CAR_SPEED_VECTOR
    0xc0,1,I,0,G,68,0,                           // STORE_WANTED_LEVEL
    0x01,0, scm::PARAM_INT8,0,                     // WAIT 0
    0x02,0,I,31 // GOTO first query
},{
    0xfe,3,L,0,0,L,1,0, // SET_CHAR_MONEY
    0x4e,0
},{{
    0x18,0x81,L,0,0, // NOT IS_CHAR_DEAD (another queued hit may have killed this actor)
    0x4d,0,I,label(sizeof(Hit)-2),
    0x51,8,L,0,0,L,1,0,I,0, // DAMAGE_CHAR
    0x18,1,L,0,0,           // IS_CHAR_DEAD
    0x4d,0,I,label(offsetof(Hit,alive))
},{
    0xa0,0,L,0,0,L,5,0,L,6,0,L,7,0, // GET_CHAR_COORDINATES
    0xe1,2,L,5,0,L,6,0,L,7,0,L,3,0,I,1,L,8,0, // CREATE_MONEY_PICKUP
    0x4e,0
},{
    0x39,0,L,2,0,I,1,
    0x4d,0,I,label(offsetof(Hit,flee)),
    0xe2,5,L,0,0,I,1, // TASK_KILL_CHAR_ON_FOOT
    0x4e,0
},{
    0xdd,5,L,0,0,I,1,scm::PARAM_FLOAT,0,0,0xa0,0x41,scm::PARAM_INT16,0xb8,0x0b,
    0x4e,0
}},{
    0x51,8,I,1,L,0,0,I,0, // counter
    0x4e,0
},{
    0x14,2,L,0,0,          // HAS_PICKUP_BEEN_COLLECTED
    0x4d,0,I,label(21),
    0x09,1,I,0,L,1,0,      // ADD_SCORE
    0x15,2,L,0,0,          // REMOVE_PICKUP
    0x4e,0
},{
    0x15,2,L,0,0,
    0x4e,0
},{
    0x0f,1,I,0,I,0,   // IS_WANTED_LEVEL_GREATER
    0x4d,0,I,label(70),
    0xa5,0,L,0,0,L,1,0,L,2,0,L,3,0,L,4,0, // CREATE_CAR
    0x75,1,L,4,0,L,5,0,
    0x29,1,L,4,0,I,6,L,6,0,L,7,0,          // CREATE_CHAR_INSIDE_CAR
    0xad,0,L,4,0,L,8,0,                    // cruise speed
    0xae,0,L,4,0,I,2,                      // emergency driving style
    0xaf,0,L,4,0,I,2,                      // pursuit
    0x4e,0
},{
    0x9a,0,I,6,L,0,0,L,1,0,L,2,0,L,3,0,L,4,0,
    0xe4,6,L,4,0,I,1, // TASK_CHAR_ARREST_CHAR
    0x4e,0
},{
    0xcd,5,L,0,0,L,1,0, // TASK_LEAVE_CAR
    0xe4,6,L,0,0,I,1,
    0x4e,0
},{
    0x41,7,I,1, // HAS_CHAR_BEEN_ARRESTED
    0x4d,0,I,label(28),
    0x10,1,I,0, // CLEAR_WANTED_LEVEL
    0xba,0,scm::PARAM_SHORT_STR,'B','U','S','T','E','D',0,0,scm::PARAM_INT16,0xb8,0x0b,I,1,
    0x4e,0
},{
    0x18,1,I,1, // IS_CHAR_DEAD
    0x4d,0,I,label(28),
    0x10,1,I,0, // CLEAR_WANTED_LEVEL
    0xba,0,scm::PARAM_SHORT_STR,'W','A','S','T','E','D',0,0,scm::PARAM_INT16,0xb8,0x0b,I,1,
    0x4e,0
},{
    0,1,2,3,4,5,6,7,8,9
},{
    0x64,1,G,Objective,0,
    0x8a,1,L,0,0,L,1,0,L,2,0,G,Objective,0, // ADD_BLIP_FOR_COORD
    0x4e,0
},{
    0x64,1,G,Objective,0,
    0xa8,2,L,0,0,L,1,0,L,2,0,L,3,0,G,Objective,0, // ADD_SPRITE_BLIP_FOR_COORD
    0x4e,0
},{
    0x64,1,G,Objective,0,0x4e,0
}};

// Each event owns its arguments, including simultaneous pedestrian spawns.
scm::Param* event(unsigned ip,const char* name) {
    if (!host.scene || !host.scene->draw_vehicle) return nullptr;
    int id=vm.startThread(ip,ip,name);
    return id<0 ? nullptr : vm.thread(id)->locals;
}
}
void resetDamage(int slot) {
    host.detach(scm::ScriptRadar::Car,slot+1);
    vm.damage.remove(scm::Parent::Car,slot+1);
}

bool reportImpact(Car& victim,const Car* source,bool& visual) {
    const bool player=source && source->occupied;
    if (!vm.rules().allowsCar({victim.rules},scm::EntityRules::Collision,player)) return false;
    visual=!(victim.rules&scm::EntityRules::HideDamage);
    const int id=int(&victim-cars)+1;
    vm.damage.vehicleImpact(id,source ? int(source-cars)+1 : 0,player ? 1 : 0);
    vm.damage.setCause(scm::Parent::Car,id,scm::Rammed);
    return true;
}
bool startScript(pc_world_view& view,float x,float y,float z) {
    host.scene=&view;
    host.controlEnabled=true;
    host.daysPassed=0;
    host.radar.reset();
    host.deathMs=host.clockMs=host.ticks=host.remainder=0;
    host.setWanted(0,false);
    host.pickups.reset();
    vm.setHost(&host);
    if (!vm.openBuffer(reinterpret_cast<const uint8_t*>(&program),sizeof program,Objective+4,false)) return false;
    vm.setGlobalInt(0,Greenwood);
    vm.setGlobalFloat(4,x); vm.setGlobalFloat(8,y); vm.setGlobalFloat(12,z);
    vm.setGlobalFloat(16,90);
    if (vm.startThread(0,0,"PCDRIVE")<0) return false;
    vm.update(0);
    return vm.globalInt(20)==1 && vm.globalInt(24)==Greenwood;
}
bool wasted() { return host.deathMs!=0; }
bool deathBanner() {
    const auto& msg=vm.missionHud().big;
    return wasted() && (!host.scene || (msg.active() && !strncmp(msg.key,"WASTED",6)));
}

// CRestart: choose once, before the camera or any other script moves CJ.
// Free roam has all cities unlocked. Use the DS defaults until MAIN
// registers hospital stations via 016C.
static void beginDeath() {
    auto& p=player::g;
    auto& dest=host.destination;
    if (!vm.restarts().choose(false,p.x,p.y,p.heading,3,dest)) {
        dest=scm::k_hospitals[0];
        for (const auto& h:scm::k_hospitals)
            if (h.distance2(p.x,p.y)<dest.distance2(p.x,p.y)) dest=h;
    }
    pc_police::standDown();
    p.speed=0;
    host.deathMs=3000;
}

void advanceDeath(pc_world_view& view,unsigned ms) {
    // Vehicle loading is optional. Keep the hospital fallback usable on
    // foot even when there is no PCDRIVE thread to run the HUD event.
    if (!host.scene && !wasted() && host.isPlayerDead()) {
        beginDeath();
        host.setWanted(0,false);
    }
    if (!wasted()) return;
    if (ms<host.deathMs) { host.deathMs-=ms; return; }
    host.deathMs=0;
    auto& p=player::g;
    auto& rules=vm.restarts();
    const int fee=rules.restartFine(false,0);
    if (fee) p.money=p.money>fee ? p.money-fee : 0;
    if (rules.deathPenalties) {
        p.armour=0;
        p.weapon={};
        p.weaponType=0;
    }
    auto& car=current();
    if (car.occupied || car.stage!=Stage::Free) {
        car.occupied=false;
        car.stage=Stage::Free;
        car.entryDoor()=car.speed=car.lateral=car.yawRate=car.power=0;
    }
    auto& clock=view.clock;
    clock.minutes_passed+=720;
    clock.hour+=12;
    if (clock.hour>=24) {
        clock.hour-=24;
        sa_clock_next_day(&clock);
    }
    p.health=p.maxHealth;
    p.breath=p.maxBreath;
    const auto& d=host.destination;
    pc_walk_restart(&view,d.x,d.y,d.z,d.heading);
}

void updateScript(unsigned ms) {
    host.clockMs+=ms;
    host.remainder+=ms*60;
    host.ticks+=host.remainder/1000;
    host.remainder%=1000;
    if (host.chaos && !pc_police::nearby()) {
        unsigned grace=ms<host.dispatchGrace ? ms : host.dispatchGrace;
        host.dispatchGrace-=grace;
        host.quietMs+=ms-grace;
        unsigned loss=host.quietMs/1000;
        host.quietMs%=1000;
        host.chaos=loss>=host.chaos ? 0 : host.chaos-loss;
        host.syncStars();
    }
    auto& pool=host.pickups;
    const unsigned revision=pool.revision;
    const auto& cj=player::g;
    for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity;i++) {
        auto& p=pool.points[i];
        if (!p.live() || p.kind!=scm::Pickups::Cash) continue;
        auto& e=pool.extra[i-scm::Pickups::Stock];
        if (e.expired(host.ticks) || e.amount<=0) {
            if (auto* a=event(offsetof(Program,remove),"PCEXPIRE")) a[0].i=i+1;
        } else if (e.available(host.ticks) && cj.health>0 && p.near(cj.x,cj.y,cj.z,1.25f)) {
            if (auto* a=event(offsetof(Program,collect),"PCCASH")) {
                p.collected=true;
                a[0].i=i+1;
                a[1].i=e.amount;
            }
        }
    }
    vm.setGlobalInt(20,selected+1);
    if (!wasted() && host.isPlayerDead() && event(offsetof(Program,death),"PCDEATH"))
        beginDeath();
    const bool pursuing=pc_police::wanted();
    for (int i=0;i<pc_police::Capacity;i++) {
        auto& patrol=pc_police::patrols[i];
        const auto base=offsetof(Program,traces)+sizeof(TraceProgram)*i;
        auto* trace=host.radar.get(vm.globalInt(patrolGlobal(i)));
        if (!pursuing || !patrol.cop.model || !patrol.cop.health) {
            if (trace) event(base+offsetof(TraceProgram,remove),"PCUNMARK");
            continue;
        }
        int target=patrol.unit ? patrol.unit : patrol.actor();
        auto type=patrol.unit ? scm::ScriptRadar::Car : scm::ScriptRadar::Char;
        if (trace && trace->target==type && trace->handle==target) continue;
        auto offset=patrol.unit ? offsetof(TraceProgram,car) : offsetof(TraceProgram,foot);
        if (auto* a=event(base+offset,"PCPATBL")) a[0].i=target;
    }
    host.localEvents=true;
    vm.update(ms);
    host.localEvents=false;
    host.trackBlips();
    if (wasted()) advanceDeath(*host.scene,ms);
    if (pc_police::detained && !pc_police::banner()) pc_police::release();
    if (pool.revision!=revision) {
        for (int i=scm::Pickups::Stock;i<scm::Pickups::Capacity;i++) {
            auto& e=pool.extra[i-scm::Pickups::Stock];
            if (pool.points[i].kind!=scm::Pickups::Cash || e.deathDrop!=scm::Pickups::None) continue;
            e.deathDrop=scm::Pickups::Temporary;
            e.droppedAt=host.ticks;
        }
    }
}
void stopScript() {
    host.radar.reset();
    host.deathMs=0;
    host.controlEnabled=true;
    if (host.scene) weather::releaseWeather();
    vm.shutdown();
    host.scene=nullptr;
}
}

extern "C" pc_vehicle_status pc_vehicle_state() {
    using namespace pc_car;
    if (!current().exists) return {};
    return {vm.globalInt(20),vm.globalInt(24),vm.globalInt(48),vm.globalFloat(28),
            vm.globalFloat(32),vm.globalFloat(36),vm.globalFloat(40),vm.globalFloat(44),
            vm.globalInt(52),{vm.globalFloat(56),vm.globalFloat(60),vm.globalFloat(64)}};
}

extern "C" pc_vehicle_status pc_vehicle_by_handle(int h) {
    using namespace pc_car;
    pc_vehicle_status result{};
    if (!host.getCarPos(h,result.x,result.y,result.z)) return {};
    result.handle=h;
    result.model=host.carInfo(h).model;
    result.occupied_handle=host.getPlayerCarHandle();
    result.heading=host.getCarHeading(h);
    result.speed=host.getCarSpeed(h);
    result.health=host.getCarHealth(h);
    host.carVelocity(h,result.velocity);
    return result;
}

void pc_ped::scriptWallet(int h,int amount) {
    using namespace pc_car;
    if (auto* a=event(offsetof(Program,wallet),"PCWALLET")) {
        a[0].i=h;
        a[1].i=amount;
    } else setCash(h,amount);
}

void pc_ped::scriptHit(int h,int damage,bool retaliate) {
    using namespace pc_car;
    if (damage<=0 || host.isCharDead(h)) return;
    if (h==1) {
        if (auto* a=event(offsetof(Program,counter),"PCCOUNTR")) {
            a[0].i=damage;
            return;
        }
    } else if (auto* a=event(offsetof(Program,hit),"PCMELEE")) {
        a[0].i=h;
        a[1].i=damage;
        a[2].i=retaliate;
        a[3].i=lookup(h)->cash;
        return;
    }
    host.localEvents=true;
    host.damageChar(h,damage,false);
    host.localEvents=false;
    if (h!=1) respond(h,retaliate,3000);
}

void pc_ped::drawCash() {
    using namespace pc_car;
    if (!host.scene) return;
    bool drawing=false;
    for (const auto& p:host.pickups.points) {
        if (!p.live() || p.kind!=scm::Pickups::Cash) continue;
        if (!drawing) {
            glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
            glDisable(GL_TEXTURE_2D);
            glDisable(GL_CULL_FACE);
            drawing=true;
        }
        glPushMatrix();
        glTranslatef(p.x,p.z+.46f+.06f*sinf(host.clockMs*.004f),-p.y);
        glRotatef(float(host.clockMs%3000)*.12f,0,1,0);
        for (int side=-1;side<=1;side+=2) {
            glPushMatrix();
            glTranslatef(side*.25f,0,0);
            glRotatef(side*90.f,0,1,0);
            glColor3ub(22,79,38);
            glRectf(-.06f,-.13f,.06f,.13f);
            glPopMatrix();
            glPushMatrix();
            glTranslatef(0,0,side*.061f);
            glColor3ub(78,192,90);
            glRectf(-.25f,-.13f,.25f,.13f);
            glTranslatef(0,0,side*.003f);
            glColor3ub(248,232,165);
            glRectf(-.05f,-.13f,.05f,.13f);
            glPopMatrix();
        }
        glPopMatrix();
    }
    if (drawing) glPopAttrib();
}

namespace pc_scm {
scm::Vm& runtime() { return pc_car::vm; }
const scm::WorldRules& rules() { return runtime().rules(); }
bool controlEnabled() { return pc_car::host.playerControlOn(); }
}

namespace pc_radar {
using namespace pc_car;
const scm::ScriptRadar& traces() { return host.radar; }
const scm::HudVisibility& visibility() { return vm.visibility(); }
void forgetChar(int h) { host.detach(scm::ScriptRadar::Char,h); }
bool objective(float x,float y,float z,int sprite) {
    if (!isfinite(x) || !isfinite(y) || !isfinite(z)) return false;
    auto* a=event(sprite ? offsetof(Program,sprite) : offsetof(Program,coord),"PCGOAL");
    if (!a) return false;
    a[0].f=x; a[1].f=y; a[2].f=z; a[3].i=sprite;
    return true;
}
bool clearObjective() { return event(offsetof(Program,removeObjective),"PCNOGOAL")!=nullptr; }
}

namespace pc_police {
using namespace pc_car;

bool wanted() { return vm.rules().traffic.emergency && vm.rules().pursuit(host.wantedLevel()) && !host.isPlayerDead(); }
// Mirror the desktop projection, with a margin for the next camera step.
// Reject the whole bounding sphere even when only its edge could appear.
bool offCamera(float x,float y,float z,float radius) {
    if (!host.scene) return false;
    const auto& v=*host.scene;
    float dx=x-v.x,dy=y-v.y,dz=z-v.z;
    float s=sinf(v.yaw),c=cosf(v.yaw);
    float forward=dx*s+dy*c;
    float depth=forward*cosf(v.pitch)-dz*sinf(v.pitch);
    float side=fabsf(dx*c-dy*s);
    float slope=.7f*(v.aspect>0 ? v.aspect : 16.f/9.f)+.25f;
    return depth < -radius || side>depth*slope+radius*sqrtf(1+slope*slope);
}

bool dispatch(const Car& spawn) {
    auto* a=event(offsetof(Program,patrol),"PCPATROL");
    if (!a) return false;
    a[0].i=Vehicle; a[1].f=spawn.x; a[2].f=spawn.y; a[3].f=spawn.z;
    a[5].f=spawn.heading*Deg; a[6].i=pc_police::Model; a[8].f=14+vm.globalInt(68)*2;
    return true;
}
bool callFoot(float x,float y,float z) {
    auto* a=event(offsetof(Program,foot),"PCFOOT");
    if (!a) return false;
    a[0].i=pc_police::Model; a[1].f=x; a[2].f=y; a[3].f=z;
    return true;
}
void dismount(int actor,int unit) {
    if (auto* a=event(offsetof(Program,exit),"PCEXIT")) {
        a[0].i=actor; a[1].i=unit;
    }
}
bool arrestPlayer() { return event(offsetof(Program,bust),"PCBUST")!=nullptr; }
bool banner() {
    auto& msg=vm.missionHud().big;
    return msg.active() && !strncmp(msg.key,"BUSTED",6);
}
}
