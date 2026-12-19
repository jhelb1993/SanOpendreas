#pragma once
#include "client.h"
#include "scene.h"
#include "../game/scm_inventory.h"

namespace mp {
enum class Phase {
    Idle,
    Opening,
    Connecting,
    Authenticating,
    Joining,
    LoadingClass,
    Selecting,
    Spawning,
    Playing,
    Failed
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
    int hp=1000;
    uint32_t updated{};
    bool correction{};
    uint8_t primary{},secondary{};
    float velocity[3]{};
    unsigned trailer{};
    uint32_t sentMotion{};
    float angular[3]{};
    bool loose{},receivedMotion{};
    unsigned source{};
    uint16_t serial{};
    VehicleDamage damage{};
    bool damageDirty{},healthDirty{},paramsDirty{},siren{},sirenCapable{},sirenDirty{},spawned{};
    int8_t engine=-1,lights=-1,alarm=-1,locked=-1;
    bool objective{};
    uint8_t openWindows{};
    int8_t hinges[6]={-1,-1,-1,-1,-1,-1};
    unsigned passengers() const;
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
    unsigned vehicle{};
    float offset[3]{};
};
struct Remote {
    Surf surf{};
    Action action{};
    unsigned car{},seat{},animation{};
    struct DoorTask {
        unsigned vehicle{},seat{};
        uint32_t start{};
        bool exiting{};
    } door;
    int contactWeapon{};
    Spawn release{};
    float releasePitch{},releaseAngle{};
    bool released{},hasAim{};
    float aimOrigin[3]{};
    float gunTravel{};
    bool attacking{},contact{};
    float pitch{};
    uint32_t strikeTime{};
    int id=-1;
    Spawn from{}, to{};
    uint32_t time{};
    int health=100, armour=0, weapon=0;
    float speed{};
    uint16_t serial{};
    bool synced{}, aiming{}, fired{};
    uint32_t aimTime{},shotTime{};
    float aimHeading{};
    uint16_t lastBullet{};
    bool shotSeen{};
    Spawn sample(uint32_t now) const;
};
class Session {
    Transport &io;
    Config config;
    uint32_t sync{}, last{}, started{}, ping{}, sent{}, now{};
    uint16_t port{}, number{}, pending{}, cookie{};
    unsigned length{}, attempts{};
    void spawnPlayer();
    Spawn spawnInfo{};
    bool awaitingRespawn{}, forceClass{}, wasted{}, releasePending{};
    struct Delivery {
        uint16_t serial{}, index{};
        uint8_t reliability{}, channel{};
    };
    struct Waiting {
        Delivery packet{};
        uint16_t offset{}, size{};
        uint32_t since{};
    } waiting[64]{};
    uint8_t backlog[16384]{};
    unsigned backlogSize{};
    uint16_t ordered[32]{}, sequenced[32]{};
    void deliver(Delivery,const uint8_t*,unsigned);
    void dispatch(uint16_t,const uint8_t*,unsigned);
    struct Fragments {
        Delivery packet{};
        uint32_t started{};
        unsigned id{},parts{},used{},received{};
        uint16_t length[16]{};
        uint8_t data[10016]{};
    } fragments[2];
    void fragment(Delivery,unsigned id,unsigned part,unsigned parts,const uint8_t*,unsigned);
    char joinPassword[33]{};
    uint8_t retry[256]{};
    uint16_t seen[128]{};
    bool received[128]{};
    void fail(const char *);
    void openRequest();
    bool wire(const uint8_t *, unsigned);
    void message(const uint8_t *, unsigned, bool reliable = true);
    void rpc(unsigned, const uint8_t * = nullptr, unsigned = 0);
    void handle(const uint8_t *, unsigned);
    void onRpc(unsigned, const uint8_t *, unsigned);
    void request();
    scm::Inventory classGear{}, sentGear{};
    uint32_t aimSent{}, gearSent{}, died{};
    uint32_t statsTime{},sentMoney{},sentDrunk{};
    bool trigger{}, sight{},throwing{};
    void sendGear();
    uint32_t throwTime{};
    struct Reliable { uint8_t data[256]; unsigned size, attempts; uint16_t seq; uint32_t time; };
    Reliable outstanding[16]{};
    void damage(bool taking,unsigned who,float amount,int weapon,int part);
    void bullet(const uint8_t*,unsigned,uint16_t);
    void die(unsigned killer,int weapon);
    char names[1000][25]{};
    uint32_t lastScores{};
    bool requestedScores{};
    // RPC 155 carries ten bytes per connected player. Keep the decode
    // buffer out of the handheld thread stack.
    uint8_t rpcPayload[10000]{};
    uint16_t localSkills[11]{};
    // For remote players track only exceptions for the four
    // twin-capable weapons, even when the player is outside stream range.
    uint8_t singleOnly[1000]{};
    static unsigned twinBit(unsigned skill) {
        return skill==0 ? 1 : skill==4 ? 2 : skill==6 ? 4 : 0;
    }
    void chatLine(const char* name,const uint8_t* text,unsigned size,unsigned color);
    char queued[129]{};
    Remote* findRemote(unsigned player);
    void motionSync(const uint8_t*,unsigned,uint16_t);
    void carSync(const uint8_t*,unsigned,uint16_t);
    void footSync(const uint8_t*,unsigned,uint16_t);

  public:
    unsigned weaponSkill(int type) const {
        // TEC-9 shares Uzi. Country rifle and sniper share the rifle stat.
        int slot=type==32 ? 6 : type==33 || type==34 ? 10 : type-22;
        return unsigned(slot)<11 ? localSkills[slot] : 999;
    }
    bool twinWeapon(unsigned who,int type) const {
        // TEC-9 shares the Micro Uzi stat. MP5 has no twin variant.
        unsigned bit=type==32 ? twinBit(6) : type>=22 && type<=28 ? twinBit(type-22) : 0;
        return who<1000 && bit && !(singleOnly[who]&bit);
    }
    Scene scene;
    uint32_t money{},drunk{};
    Action action{};
    struct Text3D {
        int id=-1;
        unsigned player{},vehicle{},rgba{};
        float x{},y{},z{},range{};
        bool los{};
        char text[1025]{};
    } text3d[128];
    explicit Session(Transport &socket) : io(socket) {}
    unsigned dialogRevision{};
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
        unsigned colour{},box{},flags{},style{},shadow{},background{};
        unsigned model{};
        float rotation[3]{},zoom{1};
        int primary{-1},secondary{-1};
        bool image() const { return style==4 || style==5; }
        bool selectable{};
        char text[801]{};
    } labels[96];
    struct Marker {
        int id=-1,model{},type{};
        float x{},y{},z{},radius{},nextX{},nextY{},nextZ{};
        bool inside{};
    } checkpoints[2],pickups[128];
    bool selecting{};
    int focus=-1;
    unsigned highlight{};
    void navigate(int delta);
    void respond(bool accept,const char* text);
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
    struct DeathNotice { char text[86]{}; uint32_t time{}; };
    DeathNotice deaths[5]{};
    bool spectating{};
    bool dead() const { return wasted; }
    uint32_t deathAge() const { return wasted ? now-died : 0; }
    bool choosingClass() const { return forceClass; }
    void changeClassOnDeath() { if (wasted && !awaitingRespawn) forceClass=true; }
    struct Spectator {
        unsigned rpc{},target{},mode{},revision{};
    } watch;
    void spectatorSync(const Spawn& eye,unsigned keys=0);
    Phase phase = Phase::Idle;
    const char *error = "";
    Spawn spawn{};
    // OnPlayerRequestClass can stage the preview away from the actual spawn.
    struct ClassView {
        Spawn actor{},eye{},target{};
        struct Track {
            Spawn from{},to{};
            uint32_t start{},duration{};
            void sample(Spawn& p,uint32_t now);
        } positionTrack,lookTrack;
        bool position{},heading{},camera{},look{};
    } preview;
    unsigned index{}, classes{}, id{};
    static constexpr int MaxCars=12;
    Vehicle cars[MaxCars]{};
    bool manualEngineLights{}, usePlayerPedAnims{};
    struct WorldSettings {
        int hour=-1, minute=0, weather=-1;
        bool ticking=false, timeChanged=false, widescreen=false;
        uint8_t wanted=0;
    } world;
    void reportDamage(const VehicleDamage& damage);
    unsigned riding{},seat{},boarding{},boardSeat{};
    Vehicle* vehicle(unsigned number);
    bool hitch(unsigned cab,unsigned trailer);
    bool driven(unsigned number) const;
    bool switchSeat();
    void motion(unsigned number,const Spawn&,const float* velocity,const float* turn,int hp,bool trailer,bool final=false);
    bool canBoard(unsigned number,unsigned place);
    bool startBoard(unsigned number,unsigned place);
    bool finishBoard();
    void exitCar();
    void drive(const Spawn&,const float* velocity,int hp,int steering,int keys);
    void impact(int attacker,int target,int type,float amount,int part=3);
    void attack() { if (!wasted && !spectating) trigger=true; }
    void releaseGrenade() { if (wasted || spectating) return; throwing=true; throwTime=now; trigger=true; }
    scm::Inventory gear{};
    bool gearChanged{}, resetGear{}, respawned{};
    int lastAttacker=-1, lastWeapon=255;
    uint32_t hitTime{};
    struct Score {
        int32_t points{};
        uint32_t pingMs{},rgb=0xffffff;
        bool known{},npc{};
    } scores[1000]{};
    const char* nickname(unsigned who) const {
        if (who>=1000) return "";
        return who==id && !names[who][0] ? config.nick : names[who];
    }
    void requestScores();
    void clickPlayer(unsigned who);
    void aim(bool aiming,bool firing,const float* eye,float yaw,float pitch,int clip,bool reload);
    void shoot(int target,int weapon,const float* origin,const float* hit);
    void (*applyHit)(int& hp,int& shield,int amount)=nullptr;
    bool moved{}, turned{};
    struct Line {
        char text[176]{};
        unsigned color{};
        // One change per eight-byte {RRGGBB} tag, indexed in visible bytes.
        struct Change { unsigned rgb; uint8_t offset; } changes[22]{};
        unsigned count{};
    };
    static constexpr unsigned History=12;
    Line history[History]{};
    unsigned lines{};
    bool chat(const char* text);
    void notice(const char* text);
    int health = 100, armour = 0;
    static constexpr unsigned MaxRemote=32;
    Remote peers[MaxRemote]{};
    char serverName[65]{};
    void join(const Config &, uint32_t, const char* password="");
    void update(uint32_t);
    void onFoot(float x, float y, float z, float angle, float speed,unsigned animation=0,float travelOffset=0,Surf surf={},float climbRate=0,
                GaitKey gait=GaitKey::None);
    void datagram(const uint8_t *, unsigned);
    void select(int);
    void accept();
    void leave();
    bool live() const { return phase != Phase::Idle && phase != Phase::Failed; }
};
} // namespace mp
