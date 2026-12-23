#pragma once
#include "client.h"
#include "receive_window.h"
#include "../game/checkpoint.h"
#include "../game/scm_steering.h"
#include "../game/world_area.h"
#include "coordinates.h"
#include "download.h"
#include "scene.h"
#include "../game/scm_inventory.h"
#include "../game/scm_menu.h"

namespace mp {
struct HitPose;
enum class Phase {
    Idle,
    Retry,
    Opening,
    Connecting,
    Authenticating,
    Joining,
    LoadingClass,
    ClassDenied,
    Selecting,
    Spawning,
    Playing,
    Failed
};
// Inferred from the victim's pose, never a timestamp supplied by a peer.
struct ImpactTime {
    uint32_t stamp{};
    bool valid{};
};
struct Spawn {
    float x{}, y{}, z{}, angle{};
    unsigned skin{};
    float pitch{},roll{};
};
struct VehicleDamage {
    uint32_t panels{},doors{};
    uint8_t lights{},tyres{};
    bool operator==(const VehicleDamage& b) const {
        return panels==b.panels && doors==b.doors && lights==b.lights && tyres==b.tyres;
    }
};
struct Vehicle {
    unsigned id{},model{};
    Spawn pos{};
    float hp=1000;
    uint32_t updated{};
    bool correction{};
    uint8_t primary{},secondary{};
    uint8_t upgrades[17]{};
    int8_t paintjob=-1;
    bool tuningDirty{},remoteBoost{},remoteBrake{},remoteHandbrake{},deathReported{};
    bool wrecked{},repairPending{};
    uint32_t wreckSince{};
    float velocity[3]{};
    unsigned trailer{};
    uint32_t thrustOrTrainSpeed{};
    unsigned trainHead{}; // Only client-created coaches have an owner.
    bool locomotive() const { return model==537 || model==538; }
    bool railEngine() const { return locomotive() || model==449; }
    int16_t steering{};
    bool landingGear{};
    uint32_t sentMotion{};
    float angular[3]{};
    bool loose{},receivedMotion{},headingDirty{};
    unsigned source{};
    uint32_t serialTime{}; // A rotation must not refresh velocity prediction.
    uint16_t serial{};
    bool staleMotion(uint16_t seq,uint32_t now) const {
        return receivedMotion && now-serialTime<2000 && uint16_t(seq-serial-1)>=32767;
    }
    void stampMotion(uint16_t seq,uint32_t now) {
        serial=seq; serialTime=now; receivedMotion=true;
    }
    int hitBy=-1,hitWeapon{};
    VehicleDamage damage{};
    bool damageDirty{},healthDirty{},paramsDirty{},siren{},sirenCapable{},sirenDirty{},spawned{};
    int8_t engine=-1,lights=-1,alarm=-1,locked=-1;
    bool objective{};
    uint8_t interior{};
    char plate[17]{};
    uint8_t openWindows{};
    int8_t hinges[6]={-1,-1,-1,-1,-1,-1};
    static unsigned capacity(unsigned model);
    unsigned passengers() const { return capacity(model); }
    unsigned driverId=65535;
    float turnRate{}; // degrees per second, driver snapshots only
    void driverSnapshot(unsigned driver,const Spawn& next,const float* speed,uint32_t now);
    float acceleration{}; // horizontal speed change in m/s²
    Spawn predicted(uint32_t now,float* motion=nullptr) const;
    float renderBlend(float gap,float vertical,float speed,float dt,bool moving,bool fresh) const;
};
struct Action {
    char name[80]{};
    uint32_t start{},duration{};
    unsigned index{},special{};
    bool holding() const { return special>=20 && special<=23; }
    float delta{};
    bool loop{},lockX{},lockY{},freeze{};
};
const char* animationName(unsigned index);
enum class GaitKey { None, Walk, Sprint };
struct Surf {
    static constexpr unsigned ObjectBase=2000;
    unsigned vehicle{};
    float offset[3]{};
    unsigned object{};
};
struct MapIcon {
    float x{},y{},z{};
    unsigned rgba{};
    int sprite=-1;
    unsigned style{};
};
struct Remote {
    unsigned streamRevision{};
    bool inModShop{};
    unsigned shopInterior{};
    uint8_t team=255;
    uint8_t fightingStyle=4;
    struct Bubble {
        unsigned rgba{};
        float range{};
        uint32_t start{},duration{};
        char text[256]{};
    } bubble;
    Surf surf{};
    Action action{};
    unsigned car{},seat{};
    uint16_t animation{},animationFlags{};
    // Rendering fallback only. Keep the received animation ID for scripts.
    enum class Gait : uint8_t { None,Walk,Run,Sprint,Launch,Glide,Land };
    Gait gait{};
    struct DoorTask {
        unsigned vehicle{},seat{};
        uint32_t start{};
        bool exiting{},taking{};
        bool reserves(unsigned car,unsigned place,uint32_t now) const {
            return vehicle==car && seat==place && !exiting && now-start<=6000;
        }
    } door;
    int doorSerial=-1;
    uint32_t doorTime{};
    int contactWeapon{};
    uint16_t contactAnimation{}; // Preserve the strike across later movement snapshots.
    Spawn release{};
    float releasePitch{},releaseAngle{};
    bool released{},hasAim{},releaseCrouched{};
    float aimOrigin[3]{};
    float gunTravel{};
    bool attacking{},contact{};
    float pitch{};
    uint32_t strikeTime{};
    bool knifeFinish{},knifeContact{};
    int id=-1;
    Spawn from{}, to{};
    uint32_t time{};
    int health=100, armour=0, weapon=0;
    float speed{};
    uint16_t serial{};
    bool synced{}, aiming{}, fired{}, cuffed{};
    uint32_t aimTime{},shotTime{};
    uint32_t hitTime{};
    unsigned hitPart{};
    uint16_t aimSerial{},blendMs=50;
    uint32_t reloadStart{};
    bool aimSeen{};
    uint8_t cameraMode{},weaponState{},zoom{},aspect{};
    float aimZ{};
    float aimHeading{};
    uint16_t lastBullet{}, previousBullets{}; // bit d-1 marks serial lastBullet-d
    bool shotSeen{},shotCancelled{};
    uint8_t shotWeapon{};
    void syncWeapon(unsigned value,uint16_t sequence,uint32_t now);
    bool visibleShot(uint32_t now,unsigned windowMs=450) const {
        return shotSeen && !shotCancelled && shotWeapon==weapon && now-shotTime<windowMs && health>0;
    }
    float travel[3]{}; // metres per second from packet 207
    void footSnapshot(const Spawn& next,const float* velocity,uint32_t now);
    Spawn sample(uint32_t now) const;
};
struct KeySample {
    int16_t x{},y{};
    uint16_t buttons{};
    uint8_t extra{};
};
class Session {
    // Keep changes between sync ticks, coalescing continuous stick motion.
    KeySample heldKeys{}, edges[8]{};
    unsigned edgeCount{}, keyVehicle{}, keySeat{};
    bool sampled{};
    KeySample takeKeys();
    KeySample sentKeys{};
    bool controlsChanged() const;
    // 207 is the largest local movement payload. 200 and 211 share its clock.
    uint8_t lastMovement[69]{}, lastAim[32]{};
    uint32_t movementSent{};
    void publishMovement(const uint8_t* packet,unsigned bytes,bool force);
    void resetSync();
    Transport &io;
    Deferred<Remote,200-entity_limits::Players> waitingPeers;
    Deferred<Vehicle,700-entity_limits::Vehicles> waitingCars;
    Remote* incomingPeer(unsigned player);
    Vehicle* incomingCar(unsigned number);
    unsigned lastDriven{},damageVehicle{};
    Vehicle* reserveVehicle(unsigned number);
    void removeCoaches(unsigned number);
    void removeVehicle(Vehicle& v);
    void expireWrecks();
    void swapCar(Vehicle& active,Vehicle& pending);
    Config config;
    uint32_t sync{}, last{}, started{}, ping{}, sent{}, now{};
    uint16_t port{}, number{}, cookie{}, sendOrder{};
    struct OmpReceive {
        uint32_t key{};
        bool requested{},negotiated{},active{},pending{};
        uint8_t reply[3]{};
    } omp;
    void receiveWire(uint8_t* data,unsigned size);
    void spawnPlayer();
    Spawn spawnInfo{};
    bool spawnApproved{}, forceClass{}, wasted{}, releasePending{};
    using Delivery=ReceiveWindow::Delivery;
    ReceiveWindow inbox;
    uint32_t orderedArrival{};
    bool drainingOrdered{};
    int artworkAckDebt{};
    uint32_t artworkAckTime{};
    uint16_t ordered[32]{}, sequenced[32]{};
    void deliver(Delivery,const uint8_t*,unsigned);
    void dispatch(uint16_t,const uint8_t*,unsigned);
    char joinPassword[33]{};
    static constexpr unsigned ReceiveHistory=ReceiveWindow::Slots*4;
    uint16_t seen[ReceiveHistory]{};
    bool received[ReceiveHistory]{};
    void fail(const char *,bool transient=false);
    void resetGame();
    bool retryable{};
    uint32_t retryStart{};
    uint8_t seenUnknown[2][32]{};
    void unsupported(bool rpc,unsigned code,unsigned bytes);
    void openRequest();
    bool wire(const uint8_t *, unsigned);
    void message(const uint8_t *, unsigned, bool reliable = true);
    void rpc(unsigned, const uint8_t * = nullptr, unsigned = 0);
    void rpcBits(unsigned,const uint8_t*,unsigned);
    void handle(const uint8_t *, unsigned,int serial=-1);
    void onRpc(unsigned, const uint8_t *, unsigned,int serial);
    void request();
    scm::Inventory classGear{}, sentGear{};
    uint32_t aimSent{}, gearSent{}, died{}, downAt{};
    uint16_t gearRepeat{};
    uint32_t statsTime{};
    void retireTarget(unsigned kind,unsigned number);
    uint16_t targetPlayer=65535,targetActor=65535;
    bool trigger{}, sight{};
    uint8_t repeatWeapon{},releaseAim[32]{};
    void sendGear(bool targetChanged=false);
    uint32_t releaseTime{};
    struct Reliable {
        uint8_t data[256];
        uint16_t size,seq;
        uint32_t first,time;
        unsigned attempts;
    };
    Reliable outstanding[17]{};
    // FIFO of unsent payloads prefixed by their bit lengths. Assign
    // sequence numbers only when the transport actually sends a frame.
    uint8_t outbox[8192]{};
    unsigned usedOut{},rtt{},variation{};
    Reliable* available();
    void transmit(const uint8_t*,unsigned,bool,Reliable*);
    void flushOutbox();
    void clearOutbound();
    void acknowledge(unsigned lo,unsigned hi);
    void damage(bool taking,unsigned who,float amount,int weapon,int part,bool actor=false);
    void bullet(const uint8_t*,unsigned,uint16_t);
    void die(unsigned killer,int weapon);
    char names[1000][25]{};
    uint32_t lastScores{};
    bool requestedScores{};
    // RPC 155 carries ten bytes per connected player. Keep the decode
    // buffer out of the handheld thread stack.
    uint8_t rpcPayload[10000]{};
    // RPC 34 can precede stream-in. Eleven 10-bit values per player.
    // Zero-filled entries decode to the server default of 999.
    struct Skills {
        uint8_t data[14]{};
        unsigned get(unsigned slot) const {
            const unsigned i=slot*10/8, shift=slot*10%8;
            return (((data[i]|unsigned(data[i+1])<<8)>>shift)&1023u)^999u;
        }
        void set(unsigned slot,unsigned level) {
            const unsigned i=slot*10/8, shift=slot*10%8;
            unsigned word=data[i]|unsigned(data[i+1])<<8;
            word=(word&~(1023u<<shift))|((level^999u)<<shift);
            data[i]=uint8_t(word);
            data[i+1]=uint8_t(word>>8);
        }
    } skills[1000]{};
    void chatLine(const char* name,const uint8_t* text,unsigned size,unsigned color);
    char queued[4][129]{};
    unsigned queuedCount{},streamTick{};
    Vehicle* activateVehicle(unsigned number);
    int activateObject(int number);
    unsigned streamSupport{};

    void motionSync(const uint8_t*,unsigned,uint16_t);
    void carSync(const uint8_t*,unsigned,uint16_t);
    void footSync(const uint8_t*,unsigned,uint16_t);

  public:
    unsigned weaponSkill(unsigned who,int type) const {
        // TEC-9 shares Uzi. Country rifle and sniper share the rifle stat.
        const unsigned slot=type==32 ? 6 : type==33 || type==34 ? 10 : unsigned(type)-22;
        return who<1000 && slot<11 ? skills[who].get(slot) : 999;
    }
    unsigned weaponSkill(int type) const { return weaponSkill(id,type); }
    bool twinWeapon(unsigned who,int type) const {
        return who<1000 && (type==22 || type==26 || type==28 || type==32) && weaponSkill(who,type)>=999;
    }
    void prioritize(const Spawn& eye,const Surf& support={});
    struct StreamCounts {
        unsigned players{},vehicles{},objects{},queuedPlayers{},queuedVehicles{},queuedObjects{};
    };
    StreamCounts streamCounts() const {
        StreamCounts c{};
        for (const auto& r:peers) c.players+=r.id>=0;
        for (const auto& v:cars) c.vehicles+=v.id!=0;
        c.queuedPlayers=waitingPeers.count;
        c.queuedVehicles=waitingCars.count;
        c.queuedObjects=scene.waiting.count;
        c.objects=scene.ordinary+scene.accessories-c.queuedObjects;
        return c;
    }
    Remote* findRemote(unsigned player);
    MapIcon icons[100];
    struct GameText {
        uint32_t start{},duration{};
        char text[201]{};
    } banners[7];
    struct Traffic {
        uint32_t sent{},received{},bytesOut{},bytesIn{};
    } traffic;
    struct ServerStats {
        unsigned sent{},received{},resends{},invalid{},duplicates{};
        uint32_t time{};
        bool valid{};
    } serverStats;
    struct Report {
        unsigned suspect{},model{},colour{},crime{};
        float x{},y{},z{};
    } reports[4];
    unsigned reportCount{};
    struct SoundCue {
        unsigned event{};
        float x{},y{},z{};
    } sounds[16];
    unsigned soundCount{};
    struct Stream {
        char url[256]{},origin[112]{};
        float x{},y{},z{},range{};
        bool spatial{},ask{},changed{};
    } stream;
    char allowedAudio[112]{};
    bool denyAudio{};
    void answerAudio(bool allow);
    Scene scene;
    Scene::ObjectEditor editor;
    void closeEditor(bool restore);
    void chooseObject(int slot,const float pos[3]);
    void changeObject(int direction);
    void finishObject(bool save);
    void clickTextDraw(unsigned id);
    void sendEdit(bool local,unsigned object,unsigned response,const float* pos,const float* rot);
    void sendAccessory(unsigned response,unsigned index,int model,int bone,const float* pos,const float* rot,const float* scale);
    uint32_t money{},drunk{};
    scm::SteeringDelay steering{};
    int cameraDrunk=-1;
    unsigned drunkStrength() const {
        if (cameraDrunk>=0) return unsigned(cameraDrunk);
        return drunk>2000 ? (drunk>12500 ? 250 : drunk/50) : 0;
    }
    uint8_t fightingStyle=4;
    Action action{};
    struct Text3D {
        int id=-1;
        unsigned player{},vehicle{},rgba{};
        float x{},y{},z{},range{};
        bool los{};
        char* text{};
    };
    // RPC 36/58 share one wire namespace. Dense slots keep frame cost
    // proportional to live labels, even for sparse player-specific IDs.
    class TextLabels {
    public:
        static constexpr unsigned Limit=2*1024;
        ~TextLabels() { reset(); }
        unsigned size() const { return count; }
        const Text3D& operator[](unsigned slot) const { return items[slot]; }
        const Text3D* find(unsigned id) const {
            return id<Limit && slots[id] ? &items[slots[id]-1] : nullptr;
        }
        void reset();
        void remove(unsigned id);
        void set(Text3D label,const char* text,unsigned length);
    private:
        Pages<Text3D,Limit,64,mem::TAG_HUD> items;
        uint16_t slots[Limit]{}; // One-based dense index, zero means absent.
        unsigned count{};
    } text3d;
    Downloads downloads;
    bool readModel(const Downloads::Model& m,unsigned kind,uint8_t* out) const {
        return downloads.read(config,m,kind,out);
    }
    explicit Session(Transport &socket) : io(socket) {}
    unsigned dialogRevision{};
    struct Menu {
        static constexpr int Rows=scm::ScriptMenu::Rows;
        char title[33]{},header[2][33]{},cell[2][Rows][33]{};
        float x{},y{},width[2]{};
        uint16_t selectable{};
        uint8_t columns{},rows{};
        bool enabled(int row) const { return unsigned(row)<rows && (selectable&(1u<<row)); }
        bool decode(const uint8_t*,unsigned);
    } menus[128];
    int menuId=-1,menuRow=-1;
    const Menu* menu() const { return menuId>=0 ? &menus[menuId] : nullptr; }
    void moveMenu(int delta);
    struct Dialog {
        int id=-1,style{},row{},rows{};
        char title[256]{},yes[256]{},no[256]{},body[4097]{};
        bool input() const { return style==1 || style==3; }
        bool list() const { return style==2 || style>=4; }
        const char* line(int index) const;
    } dialog;
    struct Label {
        int id=-1;
        float x{},y{},w{},h{},right{},bottom{};
        unsigned colour{},box{},flags{},style{},shadow{},outline{},background{};
        unsigned model{};
        float rotation[3]{},zoom{1};
        int primary{-1},secondary{-1};
        bool image() const { return style==4 || style==5; }
        bool selectable{};
        char text[801]{};
    };
    static constexpr int MaxLabels=2048+256;
    Pages<Label,MaxLabels,96,mem::TAG_HUD> labels;
    using Marker=scm::Checkpoint;
    Marker checkpoints[2];
    struct Pickup {
        int id=-1,model{},type{};
        float x{},y{},z{};
        int droppedBy=-1;
        bool inside{},fresh=true,pending{};
        uint8_t cooldown{};
        uint32_t lastReport{};
    };
    static constexpr int MaxPickups=4096, VisiblePickups=128;
    SlotPages<Pickup,MaxPickups,128> pickups;
    struct Contact {
        float x{},y{},z{};
        unsigned stamp{},area{},car{};
        bool valid{},driving{};
    } contact;
    int nearbyPickups(float x,float y,float z,const Pickup* (&out)[VisiblePickups]) const;
    bool selecting{};
    int focus=-1;
    unsigned highlight{};
    void navigate(int delta);
    void navigateLabels(int delta);
    void respond(bool accept,const char* text);
    struct CashDrop {
        float x{},y{},z{};
        unsigned amount{},start{},interior{};
        int32_t virtualWorld{};
    } cashDrops[32]{};
    unsigned sendInterval(bool vehicle) const;
    void collect(float x,float y,float z,bool driving);
    bool interfaceRpc(unsigned code,const uint8_t*,unsigned);
    struct Projectile {
        unsigned owner{},serial{},tick{};
        float p[3]{},v[3]{};
        uint32_t received{};
        bool dirty{};
    };
    Projectile shots[16]{};
    bool projectiles{},subscribe{},controllable=true;
    struct DeathNotice {
        char killer[25]{}, victim[25]{};
        uint32_t killerRGB{}, victimRGB{};
        uint8_t weapon{};
    };
    DeathNotice deaths[5]{};
    bool spectating{};
    bool dead() const { return wasted; }
    uint32_t deathAge() const { return wasted ? now-died : 0; }
    bool choosingClass() const { return forceClass; }
    void changeClassOnDeath() { if (phase==Phase::Playing && !spectating) forceClass=true; }
    // Renderer reports the end of PEDSTATE_DIE once the body has landed.
    void deathSettled() { if (wasted && !spectating && deathAge()<downAt) downAt=deathAge(); }
    struct Spectator {
        unsigned rpc{},target{},mode{},revision{};
    } watch;
    void spectatorSync(const Spawn& eye,unsigned keys=0);
    bool ompEncrypted() const { return omp.active; }
    Phase phase = Phase::Idle;
    const char *error = "";
    Spawn spawn{},footPose{};
    bool footPoseValid{},footDuck{};
    // OnPlayerRequestClass can stage the preview away from the actual spawn.
    struct ClassView {
        Spawn actor{},eye{},target{};
        struct Track {
            Spawn from{},to{};
            uint32_t start{},duration{};
            void sample(Spawn& p,uint32_t now);
        } positionTrack,lookTrack;
        int object=-1;
        bool position{},heading{},camera{},look{},findZ{};
    } preview;
    unsigned index{}, classes{}, id{};
    static constexpr int MaxCars=entity_limits::Vehicles;
    Vehicle cars[MaxCars]{};
    // Zero means absent. Keep server IDs separate from compact slot indices.
    uint8_t carSlot[2000]{}, peerSlot[1000]{};
    bool manualEngineLights{}, usePlayerPedAnims{},vehicleFriendlyFire{};
    uint8_t team=255,spawnTeam=255;
    bool teammate(unsigned player) const;
    bool protectedVehicle(unsigned number,unsigned attacker) const;
    struct InitSettings {
        bool zones=true, interiorWeapons=true, localChat{}, noEntrances{}, lan{}, instagib{};
        float chatRadius{};
        unsigned deathDrop{}, footMs=50, carMs=50, aimMs=50, multiplier=1, lagComp=1;
        uint8_t models[212]{};
    } settings;
    struct PassengerShop {
        unsigned car{},driver{};
        uint8_t previousArea{},previousCarArea{},area{};
    } passengerShop;
    void leavePassengerShop();
    void changeInterior(uint8_t area);
    void resetSpatialState();
    void resetPickupContacts();
    bool tuning(unsigned car,unsigned event,unsigned a,unsigned b=0);
    void reportVehicleDeath(unsigned number,bool sunk=false);
    struct Velocity {
        float x{},y{},z{};
        unsigned vehicle{};
        bool pending{};
        uint32_t received{};
    } launch,linear,angular;
    struct Blast {
        float x,y,z,radius;
        unsigned type;
    } blasts[16];
    unsigned blastCount{};
    struct WorldSettings {
        float gravity=.008f;
        bool stunts{},ghost{};
        struct Bounds {
            float xmax=WorldLimit,xmin=-WorldLimit,ymax=WorldLimit,ymin=-WorldLimit;
            unsigned constrain(float& x,float& y) const {
                unsigned hit=0;
                if (x<xmin || x>xmax) { x=x<xmin ? xmin : xmax; hit|=1; }
                if (y<ymin || y>ymax) { y=y<ymin ? ymin : ymax; hit|=2; }
                return hit;
            }
        } bounds;
        int hour=-1, minute=0, weather=-1, immediateWeather=-1;
        // Capture clock mode at receipt. A batch may toggle it before rendering.
        void setWeather(int type) {
            weather=type;
            if (!ticking) immediateWeather=type;
        }
        bool ticking=false, timeChanged=false, widescreen=false;
        uint8_t wanted=0, interior=0;
    } world;
    void reportDamage(const VehicleDamage& damage);
    unsigned riding{},seat{},boarding{},boardSeat{};
    bool serverPlacement{},exitRequested{};
    void clearSeat();
    Vehicle* vehicle(unsigned number);
    bool hitch(unsigned cab,unsigned trailer);
    bool driven(unsigned number) const;
    bool seatBusy(unsigned number,unsigned place,int allowedDriver=-1) const;
    bool switchSeat();
    uint32_t seatChanged{};
    int previousSeat=-1;
    bool manualSeat{};
    void motion(unsigned number,const Spawn&,const float* velocity,const float* turn,float hp,bool trailer,bool final=false);
    int boardingDriver=-1;
    bool canBoard(unsigned number,unsigned place,int driver=-1);
    bool startBoard(unsigned number,unsigned place,int driver=-1);
    bool finishBoard();
    void exitCar();
    void sampleKeys(KeySample keys);
    void resetKeys() { edgeCount=0; sampled=false; heldKeys={}; }
    void drive(const Spawn&,const float* velocity,float hp,int steering,int keys);
    bool knifeDeath{};
    void impact(int attacker,int target,int type,float amount,int part=3,bool stealth=false);
    void attack() { if (!wasted && !spectating) trigger=true; }
    void releaseGrenade() { if (wasted || spectating) return; repeatWeapon=16; releaseTime=now; trigger=true; }
    scm::Inventory gear{};
    bool gearChanged{}, resetGear{}, respawned{};
    int lastAttacker=-1, lastWeapon=255;
    uint32_t hitTime{};
    unsigned lastPart{};
    unsigned hitAge() const { return lastAttacker<0 ? ~0u : now-hitTime; }
    struct Score {
        int32_t points{};
        uint32_t pingMs{},rgb=0xffffff,joined{};
        bool known{},npc{},hiddenTag{};
        uint8_t alpha=255;
        int16_t x{},y{},z{};
        bool marked{},markerKnown{};
    } scores[1000]{};
    unsigned scoreRevision{};
    const char* nickname(unsigned who) const {
        if (who>=1000) return "";
        return who==id && !names[who][0] ? config.nick : names[who];
    }
    struct Visibility {
        float distance=70;
        bool tags=true,throughWalls{},snapshot{},targeting{},sent{};
        unsigned mode{};
        uint16_t last[4]{};
    } visibility;
    bool radarPlayer(unsigned who,float& x,float& y) const;
    bool playerPaused(const Remote& peer) const;
    void cameraTarget(unsigned kind,unsigned number);
    void weaponTarget(unsigned player=65535,unsigned actor=65535);
    void requestScores();
    void clickPlayer(unsigned who);
    void clickMap(float x,float y,float z);
    bool visibleCar(const Vehicle& v) const { return v.id && (world::visibleInArea(v.interior,world.interior) || v.id==riding); }
    char shopName[33]{};
    bool shopChanged{},findZ{};
    uint32_t findStarted{};
    void aim(bool aiming,bool firing,const float* eye,float yaw,float pitch,int clip,bool reload);
    void replayShot(Remote& r,const Spawn& centre,const HitPose& body,float range,unsigned interval);
    void shoot(int target,int weapon,const float* origin,const float* hit,unsigned car=0);
    // RPC 103 type 2 needs a live local entity.
    bool (*physicalFlags)(uint32_t& flags)=nullptr;
    // Convert a delayed mode-2 offset to vehicle space on a history match.
    bool (*pastVehicle)(unsigned car,const float* point,float* offset,unsigned mode,uint32_t now,ImpactTime& time)=nullptr;
    // Both cover checks use the original transmitted segment.
    bool (*dynamicCover)(const float* from,const float* to,unsigned source,unsigned target,uint32_t now,ImpactTime time)=nullptr;
    bool (*shotBlocked)(const float* from,const float* to)=nullptr;
    // Resolve a target against the rendered player, vehicle or occupant.
    bool (*targetFrame)(unsigned number,bool car,Spawn& out)=nullptr;
    void (*shotEffect)(int weapon,const float* from,const float* to,unsigned kind)=nullptr;
    void (*vehicleImpact)(Vehicle&,const float* origin,const float* hit)=nullptr;
    Vehicle* (*traceVehicle)(const float* origin,const float* direction,unsigned source,unsigned occupantCar,
                             float& range,float* local)=nullptr;
    void driverHit(Vehicle& v,const Remote& shooter,unsigned weapon,float amount,const float* offset);
    bool (*tyreHit)(Vehicle&,const float* local,bool localShooter)=nullptr;
    // Resolve delayed on-foot and seated hits from the original wire coordinates.
    void (*spaceChanged)()=nullptr;
    unsigned (*pastPart)(const float* point,const float* offset,unsigned mode,uint32_t now,ImpactTime& time)=nullptr;
    unsigned (*posePart)(int player,const float* local)=nullptr;
    float damageRemainder{};
    unsigned bodyPart(int player,const float* local,bool crouched) const;
    void (*recordHit)(int attacker,int weapon)=nullptr;
    void (*playerQuit)(unsigned player)=nullptr;
    void (*applyHit)(float& hp,float& shield,int amount)=nullptr;
    bool moved{}, turned{};
    struct Line {
        char timestamp[12]{};
        char text[176]{};
        unsigned color{};
        // One change per eight-byte {RRGGBB} tag, indexed in visible bytes.
        struct Change { unsigned rgb; uint8_t offset; } changes[22]{};
        unsigned count{};
    };
    static constexpr unsigned History=100;
    Line history[History]{};
    unsigned lines{};
    bool chat(const char* text);
    void notice(const char* text);
    float health = 100, armour = 0;
    static constexpr unsigned MaxRemote=entity_limits::Players;
    Remote peers[MaxRemote]{};
    // Actor IDs and player IDs can overlap. Keep a separate handle range.
    static constexpr int ActorBase=3000, MaxActors=50;
    struct Actor {
        int id=-1;
        Spawn pos{};
        float health{};
        bool invulnerable{};
        Action action{};
        unsigned revision{};
    } actors[MaxActors]{};
    unsigned actorRevision{};
    Actor* findActor(int number);
    void actorRpc(unsigned code,const uint8_t* p,unsigned n);
    char serverName[65]{};
    void join(const Config &, uint32_t, const char* password="");
    void update(uint32_t);
    // Only the frontend retries. Offline tests and tools can use update alone.
    void service(uint32_t,const char* password);
    unsigned retries{},gameRevision{},unknownRpcs{},unknownPackets{};
    bool restarting{};
    uint32_t serverTime(uint32_t local) const { return local+clockOffset; }
    uint32_t clockOffset{};
    bool timerSynced{};
    void onFoot(float x, float y, float z, float angle, float speed,unsigned animation=0,float travelOffset=0,Surf surf={},float climbRate=0,
                GaitKey gait=GaitKey::None);
    void datagram(const uint8_t *, unsigned);
    void select(int);
    void accept();
    void leave();
    bool live() const { return phase != Phase::Idle && phase != Phase::Failed; }
};
} // namespace mp
