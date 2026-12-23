#include "stream_url.h"
#include <new>
#include "session.h"
#include "world_text.h"
#include "endpoint.h"
#include <ctime>
#include <atomic>
#include <strings.h>
#if defined(__vita__)
#include <SDL_thread.h>
#else
#include <netdb.h>
#ifdef __SWITCH__
#include <switch.h>
#endif
#ifndef __3DS__
#include <pthread.h>
#endif
#endif
#include <sys/stat.h>
#if defined(__vita__)
#include <psp2/net/net.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/socket.h>
#include <unistd.h>
#endif
#include "hit.h"
#include "game/scm_objects.h"
#include "rcon.h"
#if defined(__3DS__)
#include <3ds.h>
#elif defined(__vita__)
#include <psp2/kernel/threadmgr/thread.h>
#elif defined(__unix__)
#include <time.h>
#endif
#include "build/mp/protocol.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
namespace mp {
namespace {
// Wire slot numbers differ from SCM slots. Resolve by component ID instead.
#include "../game/scm_car_mods.inc"
void componentEvent(Vehicle& v,unsigned model,bool add) {
    if (model<1000 || model>1193) return;
    const unsigned index=model-1000;
    auto& part=v.upgrades[upgrades[index].slot];
    if (!add && part!=index+1 && part!=modPairs[index]) return;
    part=add ? index+1 : 0;
    v.tuningDirty=true;
}
// RakNet 2.52 legacy framing uses MSB-first bits and little-endian integers.
struct Bits {
    uint8_t *out;
    const uint8_t *in;
    unsigned size, pos = 0;
    bool ok = true;
    Bits(uint8_t *p, unsigned n) : out(p), in(p), size(n * 8) {}
    Bits(const uint8_t *p, unsigned n) : out(nullptr), in(p), size(n * 8) {}
    unsigned bytes() const { return (pos + 7) / 8; }
    unsigned bits(unsigned n, unsigned value = 0) {
        if (!ok || n > size - pos) {
            ok = false;
            return 0;
        }
        unsigned v = 0;
        while (n--) {
            auto mask = 128u >> (pos % 8);
            if (out && ((value >> n) & 1))
                out[pos / 8] |= mask;
            v = v * 2 + !!(in[pos / 8] & mask);
            pos++;
        }
        return v;
    }
    unsigned le(unsigned n, unsigned v = 0) {
        unsigned x = 0;
        for (unsigned i = 0; i < n; i++)
            x |= bits(8, v >> (8 * i)) << (8 * i);
        return x;
    }
    unsigned compact(unsigned n, unsigned v = 0) {
        while (n > 1) {
            if (!bits(1, (v >> (8 * (n - 1))) == 0))
                return le(n, v);
            n--;
        }
        return bits(1, v < 16) ? bits(4, v) : bits(8, v);
    }
    void string(const char *s) {
        le(1, strlen(s));
        while (*s)
            le(1, *s++);
    }
};
// Stock 0.3.7 skins. ID 74 has no player model.
bool validSkin(unsigned id,const Downloads* dl=nullptr) {
    return (id<312 && id!=74) || (dl && id>=20001 && id<=30000 && dl->base(id)>=0);
}
unsigned integer(const uint8_t *p, unsigned n) { return Bits(p, n).le(n); }
float real(const uint8_t *p) {
    float f;
    memcpy(&f, p, 4);
    return f;
}
constexpr unsigned Version = 4057;
} // namespace
#include "download.inc"
void Session::fail(const char *why,bool transient) {
    inbox.reset();
    downloads.reset();
    retryable=transient && (retries || restarting || phase==Phase::Playing ||
                            phase==Phase::ClassDenied || phase==Phase::Selecting || phase==Phase::Spawning);
    if (live() && phase!=Phase::Retry)
        io.close();
    omp={};
    memset(joinPassword,0,sizeof joinPassword);
    phase = Phase::Failed;
    memset(queued,0,sizeof queued);
    clearOutbound();
    queuedCount=0;
    error = why;
}
// A mode reload keeps the socket, reliability windows, roster and chat alive.
void Session::resetGame() {
    downloads.reset();
    // Unsent gameplay events must not cross a game mode restart.
    memset(outbox,0,usedOut);
    usedOut=0;
    ++gameRevision;
    settings={};
    passengerShop={};
    serverStats={};
    reportCount=0;
    ++dialogRevision;
    index=classes=0;
    manualEngineLights=usePlayerPedAnims=moved=turned=false;
    damageRemainder=0;
    health=100;
    resetSync();
    sync=releaseTime=0;
    memset(queued,0,sizeof queued);
    queuedCount=streamTick=streamSupport=serverName[0]=0;
    for (auto& score:scores) score.markerKnown=score.marked=score.hiddenTag=false;
    for (auto& death:deaths) death={};
    editor={};
    visibility={};
    world={};
    launch=linear=angular={};
    blastCount=0;
    watch={};
    controllable=true;
    preview={};
    for (auto& icon:icons) icon={};
    for (auto& line:banners) line={};
    soundCount=0;
    stream={};
    scene.reset();
    action={};
    text3d.reset();
    waitingPeers.reset();
    waitingCars.reset();
    memset(peerSlot,0,sizeof peerSlot);
    memset(carSlot,0,sizeof carSlot);
    for (auto& peer:peers) peer={};
    for (auto& actor:actors) actor={};
    for (auto& levels:skills) levels={};
    for (auto& v:cars) v={};
    dialog={};
    menuId=menuRow=-1;
    for (auto& m:menus) m.columns=0;
    selecting=false;
    focus=-1;
    labels.release();
    for (int i=0;i<labels.size();i++) labels[i]={};
    for (auto& v:checkpoints) v={};
    pickups.reset();
    contact={};
    for (auto& drop:cashDrops) drop={};
    for (auto& s:shots) s={};
    projectiles=subscribe=false;
    clearSeat();
    lastDriven=damageVehicle=0;
    armour=0;
    gear=classGear=sentGear={};
    lastAttacker=-1;
    gearChanged=resetGear=respawned=trigger=sight=false; repeatWeapon=0;
    spectating=false;
    died=aimSent=gearSent=0;
    gearRepeat=0;
    wasted=forceClass=spawnApproved=releasePending=false;
    spawnInfo=spawn={};
    footPoseValid=footDuck=false;
    findZ=shopChanged=false;
    shopName[0]=0;
    fightingStyle=4;
    team=spawnTeam=255;
    vehicleFriendlyFire=false;
    money=drunk=statsTime=0;
    steering={};
    cameraDrunk=-1;
    targetPlayer=targetActor=65535;
}
void Session::leave() {
    if (live() && phase!=Phase::Retry) {
        if (phase >= Phase::Joining) {
            uint8_t bye=32;
            // Closing the socket immediately, so no retry slot is needed.
            transmit(&bye,8,true,nullptr);
        }
        if (live()) io.close();
    }
    resetGame();
    allowedAudio[0]=0;
    denyAudio=retryable=restarting=false;
    traffic={};
    retries=clockOffset=unknownRpcs=unknownPackets=0;
    timerSynced=false;
    memset(seenUnknown,0,sizeof seenUnknown);
    inbox.reset();
    drainingOrdered=false;
    artworkAckDebt=0;
    artworkAckTime=0;
    memset(ordered,0,sizeof ordered);
    memset(sequenced,0,sizeof sequenced);
    clearOutbound();
    memset(names,0,sizeof names);
    requestedScores=false;
    for (auto& score:scores) score={};
    lines=0;
    memset(joinPassword,0,sizeof joinPassword);
    omp={};
    phase = Phase::Idle;
}
void Session::join(const Config &cfg, uint32_t t,const char* password) {
    leave();
    if (!cfg.valid() || !password || strlen(password)>=sizeof joinPassword)
        return fail("INVALID SETTINGS");
#ifndef MP_LEGACY
    (void)t;
    return fail("NEED OPEN.MP TABLES");
#else
    strcpy(joinPassword,password);
    config = cfg;
    port = atoi(cfg.port);
    if (!io.open(cfg.ip, port))
        return fail("NETWORK ERROR",true);
    number = cookie = sendOrder = 0;
    index = classes = id = 0;
    moved = turned = false;
    damageRemainder=0;
    health = 100;
    spawn = {};
    error = "";
    memset(received, 0, sizeof received);
    phase = Phase::Opening;
    now = last = ping = started = t;
    openRequest();
#endif
}
bool Session::wire(const uint8_t *p, unsigned n) {
#ifdef MP_LEGACY
    uint8_t encoded[257]{};
    if (n >= sizeof encoded)
        return false;
    for (unsigned i = 0; i < n; i++) {
        encoded[0] ^= p[i] & 0xaa;
        encoded[i + 1] = encodeByte[p[i]] ^ ((i & 1) ? (port ^ 0xcc) : 0);
    }
    if (!io.send(encoded,n+1)) return false;
    ++traffic.sent;
    traffic.bytesOut+=n+1;
    return true;
#else
    (void)p;
    (void)n;
    return false;
#endif
}
void Session::openRequest() {
    uint8_t packet[] = {24, uint8_t(cookie), uint8_t(cookie >> 8)};
    sent = now;
    if (!wire(packet, 3))
        fail("SEND FAILED",true);
}
void Session::clearOutbound() {
    for (auto& item:outstanding) item={};
    memset(outbox,0,usedOut);
    usedOut=rtt=variation=0;
}
Session::Reliable* Session::available() {
    for (auto& item:outstanding) if (!item.size) return &item;
    return nullptr;
}
void Session::acknowledge(unsigned lo,unsigned hi) {
    for (auto& item:outstanding) {
        if (!item.size || item.seq<lo || item.seq>hi) continue;
        // A retransmitted frame's ACK cannot identify the original send.
        if (!item.attempts) {
            unsigned sample=now-item.first;
            if (!sample) sample=1;
            if (!rtt) { rtt=sample; variation=sample/2; }
            else {
                const unsigned diff=sample>rtt ? sample-rtt : rtt-sample;
                variation=(3*variation+diff)/4;
                rtt=(7*rtt+sample)/8;
            }
        }
        item={};
    }
}
void Session::message(const uint8_t* p,unsigned count,bool reliable) {
    if (!live() || phase==Phase::Retry) return;
    if (!reliable) return transmit(p,count,false,nullptr);
    if (!usedOut) {
        if (auto* slot=available()) return transmit(p,count,true,slot);
    }
    if (count>250*8) return fail("MESSAGE TOO LARGE");
    unsigned n=(count+7)/8;
    if (n+2>sizeof outbox-usedOut) return fail("RELIABLE BACKLOG FULL",true);
    outbox[usedOut++]=uint8_t(count);
    outbox[usedOut++]=uint8_t(count>>8);
    memcpy(outbox+usedOut,p,n);
    usedOut+=n;
}
void Session::flushOutbox() {
    unsigned done=0;
    while (done<usedOut) {
        auto* slot=available();
        if (!slot) break;
        const unsigned bits=outbox[done]+256u*outbox[done+1];
        transmit(outbox+done+2,bits,true,slot);
        if (!live()) return;
        done+=2+(bits+7)/8;
    }
    if (done) {
        usedOut-=done;
        memmove(outbox,outbox+done,usedOut);
        memset(outbox+usedOut,0,done);
    }
}
void Session::transmit(const uint8_t* p,unsigned count,bool reliable,Reliable* slot) {
    uint8_t data[256]{};
    Bits b(data, sizeof data);
    b.bits(1);
    b.le(2, number);
    // CScoreboard::SendNotification and CDialog::Close use RELIABLE_ORDERED on channel 0.
    // Inspect the queued RPC envelope here so retries keep the original index.
    const bool orderedClick=reliable && count>=16 && p[0]==20 && (p[1]==23 || p[1]==62);
    b.bits(4, orderedClick ? 9 : reliable ? 8 : 6);
    if (orderedClick) {
        b.bits(5,0);
        b.le(2,sendOrder++);
    }
    b.bits(1);
    b.compact(2, count);
    unsigned n = (count + 7) / 8;
    if (n > sizeof data - b.bytes())
        return fail("MESSAGE TOO LARGE");
    memcpy(data + b.bytes(), p, n);
    n += b.bytes();
    if (!wire(data, n))
        return fail("SEND FAILED",true);
    if (slot) {
        slot->seq=number;
        slot->first=slot->time=now;
        slot->attempts=0;
        slot->size=n;
        memcpy(slot->data,data,n);
    }
    number++;
}
void Session::rpc(unsigned code, const uint8_t *payload, unsigned n) {
    rpcBits(code,payload,n*8);
}
void Session::rpcBits(unsigned code,const uint8_t* payload,unsigned size) {
    uint8_t buf[192]{};
    Bits b(buf, sizeof buf);
    b.le(1, 20);
    b.le(1, code);
    b.compact(4,size);
    for (unsigned i=0;i<size/8;i++) b.le(1,payload[i]);
    if (size%8) b.bits(size%8,payload[size/8]>>(8-size%8));
    if (!b.ok)
        return fail("RPC TOO LARGE");
    message(buf, b.pos);
}
// RPC 168 has separate object, vehicle, player and actor slots.
void Session::cameraTarget(unsigned kind,unsigned number) {
    auto& v=visibility;
    if (!v.targeting || phase!=Phase::Playing) return;
    uint16_t ids[4]={65535,65535,65535,65535};
    if (kind<4 && number<65535) ids[kind]=number;
    if (v.sent && !memcmp(ids,v.last,sizeof ids)) return;
    uint8_t data[8];
    for (int i=0;i<4;i++) {
        data[2*i]=uint8_t(ids[i]);
        data[2*i+1]=uint8_t(ids[i]>>8);
    }
    memcpy(v.last,ids,sizeof ids);
    v.sent=true;
    rpc(168,data,sizeof data);
}
// CLocalPlayer::UpdateWeapons reads the aimed ped independently of RPC 170.
void Session::weaponTarget(unsigned player,unsigned actor) {
    if (phase!=Phase::Playing) return;
    if (spectating || wasted || !controllable) player=actor=65535;
    if (player>=1000 || player==id) player=65535;
    if (actor>=1000 || player!=65535) actor=65535;
    if (targetPlayer==player && targetActor==actor) return;
    targetPlayer=player;
    targetActor=actor;
    sendGear(true);
}
// A stream ID can be reused before the next local raycast. Camera and
// weapon reports have independent targets, even for the same numeric ID.
void Session::retireTarget(unsigned kind,unsigned number) {
    if (kind>=4 || number>=65535) return;
    if (visibility.sent && visibility.last[kind]==number) cameraTarget(4,65535);
    if ((kind==2 && targetPlayer==number) || (kind==3 && targetActor==number)) weaponTarget();
}
void Session::requestScores() {
    // CNetGame::UpdatePlayersInfo. Allow an immediate first sample on join.
    if (phase!=Phase::Playing || (requestedScores && now-lastScores<=3000)) return;
    requestedScores=true;
    lastScores=now;
    rpc(155);
}
void Session::clickPlayer(unsigned who) {
    if (phase!=Phase::Playing || !nickname(who)[0] || scores[who].npc) return;
    uint8_t data[]={uint8_t(who),uint8_t(who>>8),0}; // CLICK_SOURCE_SCOREBOARD
    rpc(23,data,sizeof data);
}
void Session::request() {
    spawnApproved=false;
    if (phase==Phase::Selecting || phase==Phase::ClassDenied) preview.findZ=preview.position=preview.heading=false;
    phase = Phase::LoadingClass;
    started = now;
    uint8_t data[] = {uint8_t(index), uint8_t(index >> 8)};
    rpc(128, data, 2);
}
void Session::select(int delta) {
    if ((phase!=Phase::Selecting && phase!=Phase::ClassDenied) || spectating || classes<2)
        return;
    index = (index + classes + (delta < 0 ? -1 : 1)) % classes;
    request();
}
void Session::clickMap(float x,float y,float z) {
    if (phase!=Phase::Playing || !inWorld(x,y,z) || fabsf(x)>3000 || fabsf(y)>3000) return;
    float point[]={x,y,z};
    rpc(119,reinterpret_cast<const uint8_t*>(point),sizeof point);
}
void Session::spawnPlayer() {
    resetSync();
    footPoseValid=footDuck=false;
    findZ=false;
    closeEditor(true);
    spawn=spawnInfo;
    wasted=forceClass=releasePending=false;
    spawnApproved=true;
    drunk=0;
    steering={};
    cameraDrunk=-1;
    watch={};
    controllable=true;
    sync = now;
    phase = Phase::Playing;
    preview={};
    action={};
    moved = turned = true;
    damageRemainder=0;
    health = 100;
    armour=0;
    spectating=false;
    clearSeat();
    died=0;
    lastAttacker=-1;
    team=spawnTeam;
    knifeDeath=false;
    gear=classGear;
    sentGear={};
    gearRepeat=0;
    gearChanged=respawned=true;
    trigger=sight=false; repeatWeapon=0;
    rpc(52);
}
void Session::spectatorSync(const Spawn& eye,unsigned keys) {
    if (!spectating || (!keys && now-sync<50) || !inWorld(eye.x,eye.y,eye.z)) return;
    // CLocalPlayer::ProcessSpectating sends the pad independently of
    // actor control. Keep short taps between spectator sync ticks.
    const auto pad=takeKeys();
    keys|=pad.buttons;
    const uint16_t x=uint16_t(pad.x),y=uint16_t(pad.y);
    uint8_t data[19]={212,uint8_t(x),uint8_t(x>>8),uint8_t(y),uint8_t(y>>8),uint8_t(keys),uint8_t(keys>>8)};
    memcpy(data+7,&eye.x,4);
    memcpy(data+11,&eye.y,4);
    memcpy(data+15,&eye.z,4);
    message(data,sizeof data*8,false);
    sync=now;
}
void Session::ClassView::Track::sample(Spawn& p,uint32_t now) {
    if (!duration) return;
    if (now-start>=duration) { p=to; duration=0; return; }
    // CCamera::ProcessVectorMoveLinear / ProcessVectorTrackLinear.
    // ScrInterpolateCamera maps both legal modes to nonzero SCM ease.
    const float t=.5f-.5f*cosf(3.14159265f*(float(now-start)/duration));
    p={from.x+(to.x-from.x)*t,from.y+(to.y-from.y)*t,from.z+(to.z-from.z)*t};
}
void Session::accept() {
    if (downloads.stage!=Downloads::Idle) return;
    if (phase!=Phase::Selecting && phase!=Phase::ClassDenied) return;
    if (spectating) {
        // Send secondary attack through spectator sync until the mode releases us.
        spectatorSync(preview.camera ? preview.eye : spawn,16);
        return;
    }
    if (phase==Phase::ClassDenied) {
        // A rejected class is not a valid RequestSpawn. Retry only on user input.
        request();
        return;
    }
    phase = Phase::Spawning;
    started = now;
    rpc(129);
}
void Remote::syncWeapon(unsigned value,uint16_t sequence,uint32_t now) {
    // Movement and bullets share RakNet message numbers but may arrive in
    // either order. A pre-shot snapshot still carries valid movement.
    if (shotSeen && now-shotTime<500 && uint16_t(sequence-lastBullet-1)>=32767) return;
    // Keep lastBullet for ordering even after cancelling the visual kick.
    if (weapon!=int(value) || health<=0) shotCancelled=true;
    if (weapon!=int(value)) {
        if (!aimSeen || uint16_t(sequence-aimSerial-1)<32767) weaponState=0;
        weapon=value;
    }
}
// Rz(-heading) Rx(pitch) Ry(roll), WXYZ on the wire.
static void wireRotation(const Spawn& pos,float (&q)[4]) {
    const float half=-pos.angle*.00872664626f;
    const float a=cosf(half),b=sinf(half),c=cosf(pos.pitch*.5f),d=sinf(pos.pitch*.5f);
    const float e=cosf(pos.roll*.5f),f=sinf(pos.roll*.5f);
    q[0]=a*c*e-b*d*f; q[1]=a*d*e-b*c*f;
    q[2]=a*c*f+b*d*e; q[3]=b*c*e+a*d*f;
}
static void readRotation(Spawn& pos,float w,float x,float y,float z) {
    const float scale=2/(w*w+x*x+y*y+z*z);
    const float sine=scale*(w*x+y*z);
    pos.pitch=asinf(fminf(1,fmaxf(-1,sine)));
    if (fabsf(sine)>.999999f) {
        pos.angle=-57.29578f*atan2f(scale*(w*z+x*y),1-scale*(y*y+z*z));
        pos.roll=0;
    } else {
        pos.angle=-57.29578f*atan2f(scale*(w*z-x*y),1-scale*(z*z+x*x));
        pos.roll=atan2f(scale*(w*y-x*z),1-scale*(x*x+y*y));
    }
}
static void slerp(const float* a,const float* b,float t,float (&q)[4]) {
    float dot=0;
    for (int i=0;i<4;i++) dot+=a[i]*b[i];
    float left=1-t,right=t;
    if (fabsf(dot)<.99999f) {
        const float theta=acosf(fabsf(dot)),inv=1/sinf(theta);
        left=sinf(left*theta)*inv;
        right=sinf(right*theta)*inv;
    }
    if (dot<0) right=-right;
    for (int i=0;i<4;i++) q[i]=left*a[i]+right*b[i];
}
// CRemotePlayer::UpdateOnfootRotation retains 75% of the angular error
// per reference frame. The upright case is the exact single-axis limit.
static void footRotation(Spawn& out,const Spawn& from,const Spawn& to,unsigned age) {
    if (age>=1000 || (from.angle==to.angle && from.pitch==to.pitch && from.roll==to.roll)) return;
    const float remaining=powf(.75f,age*.03f);
    if (!from.pitch && !from.roll && !to.pitch && !to.roll) {
        out.angle=to.angle+remainderf(from.angle-to.angle,360.f)*remaining;
        return;
    }
    float a[4],b[4],q[4];
    wireRotation(from,a);
    wireRotation(to,b);
    slerp(a,b,1-remaining,q);
    readRotation(out,q[0],q[1],q[2],q[3]);
}
void Remote::footSnapshot(const Spawn& next,const float* velocity,uint32_t now) {
    from=sample(now);
    // A burst of lost packets can exceed 500 ms while a runner is
    // still on the same path. Verify displacement before bridging it.
    const unsigned gap=now-time;
    const float ex=fabsf(next.x-from.x),ey=fabsf(next.y-from.y);
    const bool large=gap>500 || ex>2.f || ey>2.f;
    bool bridge=false;
    // Several packets can arrive in a single frame after an outage.
    // Compare to the previous wire position until rendering catches up.
    if (large && gap<=750 && ex<=8 && ey<=8 && synced && !car && health && !surf.vehicle && !surf.object) {
        const float dt=gap*.001f;
        const float dx=next.x-to.x-travel[0]*dt,dy=next.y-to.y-travel[1]*dt;
        bridge=travel[0]*velocity[0]+travel[1]*velocity[1]>=1 &&
               dx*dx+dy*dy<=1 && fabsf(next.z-to.z-travel[2]*dt)<=1;
    }
    // CRemotePlayer::UpdateOnfootSpeedAndPosition tests each axis.
    // Preserve the verified long-gap bridge above for continuous runners.
    const bool snap=!synced || car || fabsf(next.z-from.z)>1.f ||
        (large && !bridge);
    if (snap) from=next;
    to=next;
    time=now;
    // A teleport often carries the previous velocity for one packet.
    for (int i=0;i<3;i++) travel[i]=snap ? 0.f : velocity[i];
}
// CRemotePlayer::Process uses a shorter silence limit while moving.
// This is a network status indicator, not a judgement about idle input.
bool Session::playerPaused(const Remote& peer) const {
    if (peer.id<0 || !peer.health || !peer.synced) return false;
    const bool moving=!peer.seat && (peer.speed>0 || peer.travel[2]!=0);
    const uint32_t age=now-peer.time;
    return age<0x80000000u && age>=(moving ? 1500u : 3000u);
}

// CRemotePlayer::SetMarkerPosition only creates a coordinate marker
// outside the ped stream. Inside it, follow the higher precision sync.
bool Session::radarPlayer(unsigned who,float& x,float& y) const {
    if (who>=1000 || who==id || !visibility.mode || !scores[who].alpha) return false;
    const auto& score=scores[who];
    if (visibility.mode==1 && score.markerKnown && !score.marked) return false;
    const unsigned slot=peerSlot[who];
    if (slot && slot<=MaxRemote && peers[slot-1].id==int(who)) {
        const auto& peer=peers[slot-1];
        if (!peer.health) return false;
        const auto pos=peer.sample(now);
        x=pos.x;
        y=pos.y;
        return true;
    }
    if (visibility.mode!=1 || !score.marked) return false;
    x=score.x;
    y=score.y;
    return true;
}

Spawn Remote::sample(uint32_t now) const {
    const unsigned age=now-time;
    if (age>0x7fffffff) return to;
    Spawn out=to;
    const bool onFoot=health && !car && !surf.vehicle && !surf.object;
    if (age<blendMs) {
        const float t=float(age)/blendMs;
        const float seconds=.001f*blendMs;
        auto position=[&](float start,float target,float speed) {
            const float delta=target-start;
            // Along the line of travel the adaptive blend interval already
            // corrects drift. Applying a second correction accelerates runners
            // after packet loss. Ease stationary and lateral errors instead.
            if (!onFoot || fabsf(speed)>.001f || fabsf(delta)<=.00001f) return start+t*delta;
            // CRemotePlayer::UpdateOnfootSpeedAndPosition starts correction at
            // 0.1 times the error per 50 Hz tick. Finish at the wire target.
            const float rate=fminf(1.f,5*seconds);
            return start+delta*t*(1-(1-rate)*(1-t)*(1-t));
        };
        out.x=position(from.x,to.x,travel[0]);
        out.y=position(from.y,to.y,travel[1]);
        out.z=position(from.z,to.z,travel[2]);
    }
    if (health && !car) footRotation(out,from,to,age);
    else if (age<blendMs) out.angle=from.angle+float(age)/blendMs*remainderf(to.angle-from.angle,360.f);
    if (!onFoot) return out;
    const float v2=travel[0]*travel[0]+travel[1]*travel[1]+travel[2]*travel[2];
    if (age>=blendMs) {
        float dt=fminf((age-blendMs)*.001f,fminf(.1f,blendMs*.002f));
        if (v2*dt*dt>1.f) dt=1.f/sqrtf(v2);
        out.x+=travel[0]*dt; out.y+=travel[1]*dt; out.z+=travel[2]*dt;
    }
    // A late sample can trail our prediction. Hold only its backwards
    // component until travel catches up. Preserve turns and the wire pose.
    const float dx=out.x-from.x,dy=out.y-from.y,dz=out.z-from.z;
    const float along=dx*travel[0]+dy*travel[1]+dz*travel[2];
    const float ex=to.x-from.x,ey=to.y-from.y,ez=to.z-from.z;
    if (along<0 && v2>.25f && ex*ex+ey*ey+ez*ez<.25f) {
        out.x-=travel[0]*along/v2;
        out.y-=travel[1]*along/v2;
        out.z-=travel[2]*along/v2;
    }
    return out;
}
// A streamed player keeps the seat while outside the render pool.
template<class Active,class Waiting,class Match>
static auto findSeatClaim(Active& active,Waiting& waiting,Match match) -> decltype(&active[0]) {
    for (auto& peer:active) if (peer.id>=0 && match(peer)) return &peer;
    for (unsigned i=0;i<waiting.count;i++) {
        auto& peer=waiting.entries[waiting.order[i]];
        if (match(peer)) return &peer;
    }
    return nullptr;
}
Remote* Session::incomingPeer(unsigned player) {
    if (auto* active=findRemote(player)) return active;
    return waitingPeers.find(player);
}
Vehicle* Session::incomingCar(unsigned number) {
    if (auto* active=vehicle(number)) return active;
    return waitingCars.find(number);
}
// Swap the state, not the ID. Runtime caches rebind on server ID changes.
void Session::swapCar(Vehicle& active,Vehicle& pending) {
    carSlot[active.id]=0;
    waitingCars.exchange(active,pending);
    active.spawned=active.damageDirty=active.paramsDirty=active.tuningDirty=true;
    carSlot[active.id]=uint8_t(&active-cars+1);
}
Vehicle* Session::activateVehicle(unsigned number) {
    if (auto* v=vehicle(number)) return v;
    auto* next=waitingCars.find(number);
    if (!next) return nullptr;
    Vehicle* slot=nullptr;
    float best=-1;
    for (auto& v:cars) {
        if (v.id==riding || v.id==boarding) continue;
        float d=hypotf(v.pos.x-footPose.x,v.pos.y-footPose.y);
        if (d>best) { best=d; slot=&v; }
    }
    if (slot) swapCar(*slot,*next);
    return slot;
}
// Match resolvePose's 32-object limit. A cycle or missing link cannot
// render, so it must not permanently reserve slots in a saturated pool.
Scene::Object* Scene::activeRoot(Object& child,bool* pinned) {
    auto* root=&child;
    int first=-1;
    for (int depth=1;root->target==Scene::Object::Parent;++depth) {
        if (depth>=MaxChain) return nullptr;
        int slot=findSlot(root->parent);
        if (slot<0) return nullptr;
        if (depth==1) first=slot;
        root=&objects[slot];
    }
    // Each active link is visited separately, so mark just its direct parent.
    if (pinned && first>=0) pinned[first]=true;
    return root;
}
// Camera and editor RPCs can target objects outside the active draw budget.
// Bring in the requested parent chain before looking up a renderer slot.
int Session::activateObject(int number) {
    int chain[Scene::MaxChain],depth=0;
    int target=number;
    while (true) {
        if (depth==Scene::MaxChain) return -1;
        for (int k=0;k<depth;++k) if (chain[k]==target) return -1;
        chain[depth++]=target;
        int i=scene.findSlot(target);
        auto* obj=i>=0 ? &scene.objects[i] : scene.waiting.find(target);
        if (!obj) return -1;
        if (obj->target!=Scene::Object::Parent) break;
        target=obj->parent;
    }
    if (!scene.waiting.count) return scene.findSlot(number);
    bool pinned[Scene::Capacity]{};
    for (auto& o:scene.objects) if (o.id>=0 && o.target==Scene::Object::Parent)
        scene.activeRoot(o,pinned);
    for (int k=0;k<depth;++k) {
        int i=scene.findSlot(chain[k]);
        if (i>=0) pinned[i]=true;
    }
    const auto& eye=footPoseValid ? footPose : spawn;
    while (depth) {
        int next=chain[--depth];
        if (scene.findSlot(next)>=0) continue;
        int victim=-1;
        float farthest=-1;
        for (int i=0;i<Scene::Capacity;++i) {
            const auto& obj=scene.objects[i];
            if (pinned[i] || obj.id==preview.object || unsigned(obj.id)==streamSupport ||
                (editor.mode && editor.slot==i) ||
                (obj.target==Scene::Object::Player && unsigned(obj.parent)==id)) continue;
            float x=obj.pos[0]-eye.x,y=obj.pos[1]-eye.y,z=obj.pos[2]-eye.z;
            float d=x*x+y*y+z*z;
            if (d>farthest) { farthest=d; victim=i; }
        }
        if (victim<0) return -1;
        scene.exchange(scene.objects[victim],*scene.waiting.find(next));
        pinned[victim]=true;
    }
    return scene.findSlot(number);
}

void Session::prioritize(const Spawn& eye,const Surf& support) {
    streamSupport=support.object;
    if (phase!=Phase::Playing || (streamTick && now-streamTick<100)) return;
    streamTick=now;
    auto distance=[&](float x,float y,float z) {
        x-=eye.x; y-=eye.y; z-=eye.z;
        return x*x+y*y+z*z;
    };
    // Rank a bounded batch in one scan per pool. Negative scores pin
    // active entries and move queued targets ahead of ordinary entries.
    // Preserve FIFO order on ties and require a 20% distance advantage.
    constexpr int batch=entity_limits::Vehicles>=32 ? 8 : 4;
    auto choose=[](auto& active,auto& queue,int limit,auto score,auto exchange) {
        if (!queue.count) return;
        struct Candidate { float rank; int slot; };
        Candidate incoming[batch],outgoing[batch];
        int in=0,out=0;
        auto insert=[limit](Candidate* list,int& count,float rank,int slot) {
            if (count==limit && rank>=list[count-1].rank) return;
            if (count<limit) ++count;
            int pos=count-1;
            while (pos && rank<list[pos-1].rank) {
                list[pos]=list[pos-1];
                --pos;
            }
            list[pos]={rank,slot};
        };
        for (unsigned i=0;i<queue.count;i++) {
            int slot=queue.order[i];
            float d=score(queue.entries[slot],-1);
            if (d<1e30f) insert(incoming,in,d,slot);
        }
        if (!in) return;
        int index=0;
        for (auto& v:active) {
            float d=score(v,index);
            if (d>=0) insert(outgoing,out,-d,index);
            ++index;
        }
        for (int i=0,j=0;i<in && j<out;) {
            auto& next=queue.entries[incoming[i++].slot];
            float d=score(next,-1);
            if (d>=1e30f) continue;
            while (j<out && score(active[outgoing[j].slot],outgoing[j].slot)<0) ++j;
            if (j==out || d>=-outgoing[j].rank*.64f) break;
            exchange(active[outgoing[j++].slot],next);
        }
    };
    // Camera, editor and surf chains may terminate in another pool.
    // Resolve the anchors before ranking players and vehicles.
    Scene::Object* anchors[3]{};
    if (waitingPeers.count || waitingCars.count) {
        auto rootFor=[&](int slot) -> Scene::Object* {
            return slot>=0 && slot<Scene::Capacity ? scene.activeRoot(scene.objects[slot]) : nullptr;
        };
        if (preview.object>=0) anchors[0]=rootFor(scene.findSlot(preview.object));
        if (editor.mode && editor.mode!=27) anchors[1]=rootFor(editor.slot);
        if (support.object) anchors[2]=rootFor(scene.findSlot(support.object));
    }
    auto anchored=[&](Scene::Object::Target type,int number) {
        for (auto* root:anchors)
            if (root && root->target==type && root->parent==number) return true;
        return false;
    };
    choose(peers,waitingPeers,batch/2,[&](const Remote& r,int) {
        if (r.id<0 || anchored(Scene::Object::Player,r.id) || (watch.rpc==126 && watch.target==unsigned(r.id)) ||
            (riding && r.car==riding)) return -1.f;
        return distance(r.to.x,r.to.y,r.to.z);
    },[&](Remote& active,Remote& pending) {
        peerSlot[active.id]=0;
        waitingPeers.exchange(active,pending);
        active.contact=false;
        active.from=active.to;
        peerSlot[active.id]=uint8_t(&active-peers+1);
    });
    const auto* watched=watch.rpc==126 ? findRemote(watch.target) : nullptr;
    const unsigned cameraCar=watched ? watched->car : watch.rpc==127 ? watch.target : 0;
    choose(cars,waitingCars,batch/2,[&](const Vehicle& v,int) {
        if (!v.id || v.id==riding || v.id==boarding || v.id==support.vehicle ||
            cameraCar==v.id || anchored(Scene::Object::Vehicle,v.id)) return -1.f;
        if (auto* cab=vehicle(riding); cab && cab->trailer==v.id) return -1.f;
        return visibleCar(v) ? distance(v.pos.x,v.pos.y,v.pos.z) : 1e30f;
    },[&](Vehicle& active,Vehicle& pending) { swapCar(active,pending); });
    if (!scene.waiting.count) return;
    bool parent[Scene::Capacity]{};
    for (auto& o:scene.objects) if (o.id>=0 && o.target==Scene::Object::Parent)
        scene.activeRoot(o,parent);
    choose(scene.objects,scene.waiting,batch,[&](Scene::Object& o,int slot) {
        if (o.id<0 || o.id==preview.object || unsigned(o.id)==support.object) return -1.f;
        if (slot>=0 && (parent[slot] || (editor.mode && editor.slot==slot))) return -1.f;
        auto* root=scene.activeRoot(o);
        if (!root) return 1e30f;
        if (root->target==Scene::Object::Player) {
            if (unsigned(root->parent)==id) return -1.f;
            auto* r=findRemote(root->parent);
            return r ? distance(r->to.x,r->to.y,r->to.z) : 1e30f;
        }
        if (root->target==Scene::Object::Vehicle) {
            auto* v=vehicle(root->parent);
            return v && visibleCar(*v) ? distance(v->pos.x,v->pos.y,v->pos.z) : 1e30f;
        }
        if (root->duration) root->sample(now);
        return distance(root->pos[0],root->pos[1],root->pos[2]);
    },[&](Scene::Object& active,Scene::Object& pending) {
        if (pending.target==Scene::Object::Parent) {
            int base=scene.findSlot(pending.parent);
            if (base>=0) parent[base]=true;
        }
        scene.exchange(active,pending);
    });
}
Remote* Session::findRemote(unsigned player) {
    if (player>=1000) return nullptr;
    unsigned slot=peerSlot[player];
    return slot && slot<=MaxRemote && peers[slot-1].id==int(player) ? &peers[slot-1] : nullptr;
}
// A foot or passenger snapshot can be the only indication of an exit.
// Keep the last predicted pose and fence off earlier loose-body updates
// without extending the prediction window or detaching the trailer.
static void releaseDriver(Vehicle* car,const Remote& rider,uint16_t serial,uint32_t now) {
    if (!car || rider.seat || car->driverId!=unsigned(rider.id)) return;
    if (!car->staleMotion(serial,now)) car->stampMotion(serial,now);
    car->pos=car->predicted(now);
    car->driverId=65535;
    car->turnRate=car->acceleration=0;
    for (auto& axis:car->angular) axis=0;
    for (auto& axis:car->velocity) axis=0;
    car->steering=0;
    car->remoteBrake=car->remoteHandbrake=car->remoteBoost=false;
}

// Server FootSync uses conditional axes, a normalized quaternion and
// compressed velocity. Never apply a partial snapshot to an actor.
void Session::footSync(const uint8_t* p,unsigned n,uint16_t serial) {
    if (phase!=Phase::Playing || n<3) return;
    Bits b(p+1,n-1);
    auto* r=incomingPeer(b.le(2));
    if (!r || (r->synced && (serial==r->serial || uint16_t(serial-r->serial)>=32768))) return;
    auto readFloat=[&]() {
        uint32_t v=b.le(4);
        float f;
        memcpy(&f,&v,sizeof f);
        return f;
    };
    int side=b.bits(1) ? int16_t(b.le(2)) : 0;
    int longitudinal=b.bits(1) ? int16_t(b.le(2)) : 0;
    unsigned keys=b.le(2);
    Spawn next{readFloat(),readFloat(),readFloat(),0,r->to.skin};
    unsigned signs=b.bits(4);
    auto component=[&](unsigned bit) { return b.le(2)*((signs&bit) ? -1.f : 1.f)/65535.f; };
    float x=component(4),y=component(2),z=component(1);
    float w2=1-x*x-y*y-z*z;
    float w=sqrtf(fmaxf(0,w2))*((signs&8) ? -1.f : 1.f);
    readRotation(next,w,x,y,z);
    unsigned ha=b.le(1),weapon=b.le(1)&63;
    unsigned special=b.le(1);
    // ProcessSpecialAction preserves the restraint/carry pose during
    // the two vehicle transition tasks. Hang-up is never a held pose.
    if ((special==3 || special==4) && (r->action.special==24 || r->action.special==25))
        special=r->action.special;
    if (special==13) special=0;
    float speed=readFloat();
    float velocity[3]{};
    if (speed>.00001f) for (float& axis:velocity) axis=(b.le(2)/32767.5f-1)*speed*50;
    Surf surf{};
    if (b.bits(1)) {
        surf.vehicle=b.le(2);
        for (float& f:surf.offset) f=readFloat();
        if (surf.vehicle>=4100) surf={};
        else if (surf.vehicle>=Surf::ObjectBase) {
            surf.object=surf.vehicle-Surf::ObjectBase;
            surf.vehicle=0;
            if (scene.findSlot(surf.object)<0) surf={};
        } else if (!surf.vehicle || !vehicle(surf.vehicle)) surf={};
        for (float f:surf.offset) if (!std::isfinite(f) || fabsf(f)>100.f) { surf={}; break; }
    }
    unsigned animWord=b.bits(1) ? b.le(4) : 0;
    // CRemotePlayer::UpdateOnfoot ignores queued animation markers.
    if (animWord&0x80000000u) animWord=0;
    unsigned animation=animWord&65535;
    if (!b.ok || !inWorld(next.x,next.y,next.z) || w2<-.001f || !(speed>=0 && speed<=100)) return;
    const unsigned interval=settings.lan ? 15 : settings.footMs>150 ? 150 : settings.footMs;
    const unsigned gap=now-r->time;
    const bool delayed=r->synced && !r->car && gap>2*interval && gap<=500;
    const bool running=r->synced && !r->car && r->health && (ha>>4) &&
                       !surf.vehicle && !surf.object &&
                       r->travel[0]*velocity[0]+r->travel[1]*velocity[1]>1;
    const float previousVertical=r->travel[2];
    r->footSnapshot(next,velocity,now);
    // Spread the first correction after missing updates over at most one
    // extra interval. A regular snapshot restores negotiated timing.
    r->blendMs=delayed ? (interval>75 ? 150 : 2*interval) : interval;
    // Packet arrival spacing is noisy. For steady motion, interpolate
    // over the actual distance at the reported speed, correcting the
    // residual phase error over several updates instead of a single tick.
    if (running) {
        const float dx=next.x-r->from.x,dy=next.y-r->from.y;
        const float dot=dx*velocity[0]+dy*velocity[1];
        const float v2=velocity[0]*velocity[0]+velocity[1]*velocity[1];
        if (dot>0 && dot*dot>.9f*v2*(dx*dx+dy*dy)) {
            const float ms=1000*dot/v2;
            const float error=ms-interval;
            // Reject small arrival jitter gently. Drain a burst backlog faster
            // without making the recovery rate jump at the threshold.
            const float window=190-fminf(75,fmaxf(0,error-55));
            const float rate=fminf(2.6f,1+error/fmaxf(window,interval*2));
            r->blendMs=uint16_t(fminf(240,fmaxf(1,roundf(ms/rate))));
        }
    }
    if (surf.vehicle!=r->surf.vehicle || surf.object!=r->surf.object) {
        r->from=next;
        for (auto& axis:r->travel) axis=0;
    }
    r->surf=surf;
    // Vertical movement is independent of the walking cycle. Reconstruct
    // ordinary locomotion when the sender supplies controls but no IFP.
    r->speed=hypotf(velocity[0],velocity[1]);
    using Gait=Remote::Gait;
    const auto prior=gap<=500 && !r->car ? r->gait : Gait::None;
    r->gait=Gait::None;
    if (!animation && !special && (ha>>4) && !surf.vehicle && !surf.object) {
        const bool airborne=prior==Gait::Launch || prior==Gait::Glide;
        if (airborne && fabsf(velocity[2])<.1f && previousVertical<=.1f)
            r->gait=Gait::Land;
        else if (airborne) r->gait=Gait::Glide;
        else if ((keys&32) && velocity[2]>.5f) r->gait=Gait::Launch;
        else if (r->speed>.1f)
            r->gait=(keys&1024) ? Gait::Walk : (keys&8) ? Gait::Sprint :
                    r->speed<=2.2f ? Gait::Walk : Gait::Run;
    }
    r->gunTravel=animation>=1160 && animation<=1163 && (side || longitudinal)
        ? atan2f(-side,-longitudinal) : 0.f;
    r->health=(ha>>4)==15 ? 100 : (ha>>4)*7;
    r->armour=(ha&15)==15 ? 100 : (ha&15)*7;
    if (r->car) releaseDriver(incomingCar(r->car),*r,serial,now);
    r->car=r->seat=0;
    r->cuffed=false;
    bool attack=(keys&4)!=0;
    // Grenades use a single release per fire edge. A held key must never
    // spawn a second grenade, including when a neutral sync frame is lost.
    if (weapon!=16 || animation==644 || (!attack && animation!=645 && now-r->strikeTime>300))
        r->released=false;
    bool throwEdge=weapon==16 && !r->released && animation!=644 &&
                   (!r->attacking || r->weapon!=16 || animation==645 || animation==646);
    const bool finishing=weapon==4 && animation==747;
    if (!finishing) r->knifeFinish=false;
    // A missing neutral snapshot must not swallow the next combo contact.
    // Never reinterpret repeated 747 frames as ordinary knife hits.
    const bool combo=animation!=r->animation && now-r->strikeTime>=150 &&
        (weapon==4 ? animation>=749 && animation<=751 :
         (animation>=1136 && animation<=1138) || (animation>=472 && animation<=474) ||
         (animation>=482 && animation<=484) || (animation>=494 && animation<=496) ||
         animation==504 || animation==505);
    bool melee=finishing ? !r->knifeFinish :
        (weapon==0 || weapon==4) && (!r->attacking || combo || now-r->strikeTime>=600);
    const bool heavy=weapon==35 || weapon==36 || weapon==37 || weapon==39 || weapon==40;
    bool pulse=heavy && (!r->attacking || r->weapon!=int(weapon) || now-r->strikeTime>=(weapon==37 ? 80u : 500u));
    // A late neutral snapshot can split a repeated release into two edges.
    if (heavy && weapon!=37 && r->contactWeapon==int(weapon) && now-r->strikeTime<350)
        pulse=false;
    if (attack && (throwEdge || melee || pulse)) {
        r->knifeContact=finishing;
        if (finishing) r->knifeFinish=true;
        r->contact=true;
        r->contactWeapon=weapon;
        r->contactAnimation=animation;
        r->strikeTime=now;
        r->release=next;
        r->releaseCrouched=special==1 || animation==1274 || animation==1216 ||
            animation==1158 || animation==1159;
        r->releaseAngle=next.angle*.01745329252f;
        r->releasePitch=0;
        if (weapon==16 || heavy) {
            r->released=weapon==16;
            if (r->hasAim && now-r->aimTime<=100) {
                r->releaseAngle=r->aimHeading;
                r->releasePitch=r->pitch;
            }
        }
    }
    unsigned previousAnimation=r->animation;
    r->animation=animation;
    r->animationFlags=animWord>>16;
    // A new special action can replace a looping ApplyAnimation without
    // a separate ClearAnimations RPC.
    if (special!=r->action.special && (special || r->action.holding())) {
        r->action={};
        previousAnimation=0;
    }
    r->action.special=special;
    if (r->action.holding() && previousAnimation!=animation) {
        auto& a=r->action;
        a={}; a.special=special;
        const char* name=animationName(animation);
        // An item switch can carry the previous tick's gesture in 207.
        const bool smoke=special==21;
        if (smoke ? !strcmp(name,"GANGS:SMKCIG_PRTL") :
            (!strcmp(name,"BAR:DNK_STNDM_LOOP") || !strcmp(name,"BAR:DNK_STNDF_LOOP"))) {
            strcpy(a.name,name);
            a.index=animation;
            a.start=now;
            a.delta=special==21 ? 700.f : 4.f;
            a.duration=special==21 ? 2750 : 0;
        }
    }
    r->attacking=attack;
    r->syncWeapon(weapon,serial,now);
    r->aiming=(keys&128)!=0;
    r->serial=serial;
    r->synced=true;
}
// Drop only unsent contacts. Server-owned pickups and their notification
// cooldowns survive a move, but a previous life cannot claim a reward.
void Session::resetPickupContacts() {
    contact={};
    for (int i=0;i<pickups.size();++i) {
        auto& p=pickups[i];
        p.inside=p.pending=false;
        p.fresh=true;
    }
}
// A dimension change can happen without a position RPC. Keep the
// authoritative streams, but never sweep contacts or replay shots across it.
void Session::resetSpatialState() {
    streamTick=streamSupport=0;
    scene.dirty=true;
    resetPickupContacts();
    footPoseValid=false;
    blastCount=0;
    for (auto& shot:shots) shot={};
    for (auto& peer:peers) if (peer.id>=0) {
        peer.from=peer.to;
        for (auto& axis:peer.travel) axis=0;
        peer.contact=peer.fired=false;
    }
    if (spaceChanged) spaceChanged();
}

void Session::changeInterior(uint8_t area) {
    if (area==world.interior) return;
    world.interior=area;
    resetSpatialState();
    rpc(118,&world.interior,1);
}

void Session::leavePassengerShop() {
    const auto old=passengerShop;
    passengerShop={};
    if (!old.car) return;
    if (auto* v=vehicle(old.car); v && v->interior==old.area) v->interior=old.previousCarArea;
    if (world.interior==old.area) changeInterior(old.previousArea);
}
bool Session::tuning(unsigned car,unsigned event,unsigned a,unsigned b) {
    if (phase!=Phase::Playing || wasted || spectating || seat || riding!=car) return false;
    auto* v=vehicle(car);
    if (!v || !v->hp) return false;
    switch (event) {
    case 1:
        if (a>3) return false;
        v->paintjob=a==3 ? -1 : int(a);
        v->tuningDirty=true;
        break;
    case 2:
        if (a<1000 || a>1193) return false;
        componentEvent(*v,a,true);
        break;
    case 3:
        if (a>255 || b>255) return false;
        v->primary=a;
        v->secondary=b;
        break;
    case 4:
        if (a>1 || b>255) return false;
        break;
    default: return false;
    }
    // Client layout differs from the server broadcast (player, type, car, args).
    uint8_t data[16]{};
    Bits out(data,sizeof data);
    out.le(4,car); out.le(4,a); out.le(4,b); out.le(4,event);
    rpc(96,data,sizeof data);
    return true;
}
void Session::chatLine(const char* name,const uint8_t* text,unsigned size,unsigned color) {
    if (!size) return;
    auto& line=history[lines%History];
    const auto received=std::time(nullptr);
    line.timestamp[0]=0;
    if (auto* local=std::localtime(&received))
        std::strftime(line.timestamp,sizeof line.timestamp,"[%H:%M:%S] ",local);
    line.color=color;
    line.count=0;
    unsigned used=name ? snprintf(line.text,sizeof line.text,"%s: ",name) : 0;
    // CChat::AddChatMessage colours only the prefix. A leading colour
    // tag replaces this transition at the same visible byte.
    if (name && color!=0xffffff)
        line.changes[line.count++]={0xffffff,uint8_t(used)};
    for (unsigned i=0;i<size && used+1<sizeof line.text;i++) {
        // Remove valid tags before layout, keeping changes at visible offsets.
        if (text[i]=='{' && size-i>=8 && text[i+7]=='}') {
            unsigned rgb=0,j=1;
            for (;j<=6;j++) {
                unsigned c=text[i+j];
                if (c>='0' && c<='9') rgb=16*rgb+c-'0';
                else if ((c|32)>='a' && (c|32)<='f') rgb=16*rgb+(c|32)-'a'+10;
                else break;
            }
            if (j==7) {
                if (!used) line.color=rgb;
                else if (line.count && line.changes[line.count-1].offset==used)
                    line.changes[line.count-1].rgb=rgb;
                else if (line.count<sizeof line.changes/sizeof line.changes[0])
                    line.changes[line.count++]={rgb,uint8_t(used)};
                i+=7;
                continue;
            }
        }
        line.text[used++]=text[i]<32 ? ' ' : text[i]==127 ? '?' : char(text[i]);
    }
    line.text[used]=0;
    if (used) ++lines;
}
void Session::notice(const char* text) {
    chatLine(nullptr,reinterpret_cast<const uint8_t*>(text),strlen(text),0xffca72);
}
bool Session::chat(const char* text) {
    if (phase!=Phase::Playing || !text) return false;
    while (*text==' ') ++text;
    size_t n=strlen(text);
    if (!n || n>128 || (text[0]=='/' && n<2)) return false;
    if (strpbrk(text,"\r\n")) return false;
    const Rcon rcon(text);
    if (rcon.command && (!*rcon.command || (rcon.password && !*rcon.password))) {
        notice(rcon.password ? "RCON PASSWORD REQUIRED" : "USE /rcon COMMAND");
        return false;
    }
    if (queuedCount==4) { notice("CHAT QUEUE FULL"); return false; }
    memcpy(queued[queuedCount++],text,n+1);
    return true;
}
void Scene::reset() {
    waiting.reset();
    memset(slots,0,sizeof slots);
    for (auto& o:objects) o={};
    ordinary=accessories=0;
    materials.release();
    freeMaterial=highWater=materialCount=materialFailures=0;
    for (int i=0;i<materials.size();++i) materials[i]={};
    zones.reset();
    removals.release();
    count=0;
    memset(heads,0,sizeof heads);
    dirty=true;
}
static float objectDistance(const float* a,const float* b) {
    const float x=a[0]-b[0],y=a[1]-b[1],z=a[2]-b[2];
    return sqrtf(x*x+y*y+z*z);
}
// CObject::Rotate builds the MoveObject target in Z-X-Y order. The
// shared SCM pose used by the renderer and collision grid stores Z-Y-X.
static void objectQuaternion(const float* degrees,float* q,bool target) {
    constexpr double halfRad=0.008726646259971648;
    const double x=degrees[0]*halfRad,y=degrees[1]*halfRad,z=degrees[2]*halfRad;
    const double cx=cos(x),sx=sin(x),cy=cos(y),sy=sin(y),cz=cos(z),sz=sin(z);
    const double xy=target ? sx*sy : -sx*sy;
    q[0]=float(cz*sx*cy-sz*cx*sy);
    q[1]=float(cz*cx*sy+sz*sx*cy);
    q[2]=float(sz*cx*cy+cz*xy);
    q[3]=float(cz*cx*cy-sz*xy);
}
// CObject::Process interpolates orientation by the fraction of travel.
// The normalized linear limit avoids division by zero for equivalent poses.
static void sampleRotation(Scene::Object& o,float t) {
    float q[4];
    slerp(o.startQuat,o.targetQuat,t,q);
    scm::ObjectPose pose{};
    if (!pose.setQuaternion(q[0],q[1],q[2],q[3])) return;
    const auto& m=pose.basis;
    constexpr float deg=57.29577951f;
    const float horizontal=hypotf(m[0][0],m[0][1]);
    o.rot[1]=atan2f(-m[0][2],horizontal)*deg;
    if (horizontal<1.e-6f) {
        o.rot[0]=0;
        o.rot[2]=pose.heading;
    } else {
        o.rot[0]=atan2f(m[1][2],m[2][2])*deg;
        o.rot[2]=atan2f(m[0][1],m[0][0])*deg;
    }
}
void Scene::Object::restart(uint32_t now) {
    start=now;
    memcpy(from,pos,sizeof pos);
    if (rotating) objectQuaternion(rot,startQuat,false);
    duration=1000.f*objectDistance(from,to)/speed;
    if (!duration) {
        memcpy(pos,to,sizeof pos);
        if (rotating) sampleRotation(*this,1);
    }
}
void Scene::Object::sample(uint32_t now) {
    if (!duration) return;
    const float elapsed=float(now-start);
    const bool done=elapsed>=duration;
    const float f=done ? 1 : elapsed/duration;
    for (int k=0;k<3;k++)
        pos[k]=done ? to[k] : from[k]+(to[k]-from[k])*f;
    if (rotating) sampleRotation(*this,f);
    if (done) duration=0;
}
void Scene::advance(uint32_t now) {
    for (auto& o:objects) if (o.id>=0 && o.duration) {
        o.sample(now);
        dirty=true;
    }
}
bool Scene::removed(int model,float x,float y,float z) const {
    if (!count) return false;
    for (int bucket:{model&255,256}) for (unsigned i=heads[bucket];i;) {
        const auto& r=removals[i-1];
        float dx=x-r.x,dy=y-r.y,dz=z-r.z;
        if ((r.model==-1 || r.model==model) && dx*dx+dy*dy+dz*dz<=r.r2) return true;
        i=r.next;
    }
    return false;
}
static bool materialEntry(Bits& b,Scene::Material& m) {
    auto& v=m.value;
    v.kind=b.le(1);
    m.index=b.le(1);
    if (m.index>=16) return false;
    auto name=[&](char* dst) {
        unsigned len=b.le(1);
        if (len>=64) return false;
        for (unsigned i=0;i<len;i++) {
            unsigned c=b.le(1);
            if (c<32 || c=='/' || c==92 || c==':') return false;
            dst[i]=char(c);
        }
        return b.ok;
    };
    if (v.kind==1) {
        v.model=b.le(2);
        if (!name(v.txd) || !name(v.texture)) return false;
        // Both packed and original texture lookups use extensionless dictionaries.
        size_t len=strlen(v.txd);
        if (len>4 && v.txd[len-4]=='.' && (v.txd[len-3]|32)=='t' &&
            (v.txd[len-2]|32)=='x' && (v.txd[len-1]|32)=='d') v.txd[len-4]=0;
        v.color=b.le(4);
        return b.ok;
    }
#ifdef MP_STRINGS
    if (v.kind==2) {
        v.size=b.le(1);
        if (!name(v.texture)) return false;
        v.fontSize=b.le(1);
        v.bold=b.le(1);
        v.color=b.le(4);
        v.background=b.le(4);
        v.align=b.le(1);
        unsigned count=b.compact(2),node=510,used=0;
        if (!b.ok || count>b.size-b.pos) return false;
        while (count--) {
            node=mpTree[node-256][b.bits(1)];
            if (node<256) {
                if (node && node!=13 && used<sizeof v.text-1) v.text[used++]=char(node);
                node=510;
            }
        }
        return b.ok;
    }
#endif
    return false;
}
void Scene::clearMaterials(Object& o) {
    for (auto& handle:o.material) if (handle) {
        auto& entry=materials[handle-1];
        entry.owner=-1;
        entry.next=freeMaterial;
        freeMaterial=handle;
        handle=0;
        --materialCount;
    }
}

// Reserve before committing a replacement. A truncated RPC or allocation
// failure must leave the old object's appearance and handles intact.
bool Scene::reserveMaterials(const Object& old,unsigned needed) {
    unsigned live=materialCount;
    for (auto h:old.material) if (h) --live;
    while (live+needed>unsigned(materials.size())) if (!materials.grow()) {
        if (!materialFailures++) fprintf(stderr,"Object material allocation failed at %u overrides\n",materialCount);
        return false;
    }
    return true;
}

void Scene::store(Object& o,Material& m) {
    auto& handle=o.material[m.index];
    if (!handle) {
        if (freeMaterial) {
            handle=freeMaterial;
            freeMaterial=materials[handle-1].next;
        } else handle=++highWater;
        ++materialCount;
    }
    m.owner=o.id;
    materials[handle-1]=m;
}

void Scene::exchange(Object& active,Object& pending) {
    if (unsigned(active.id)<2000) slots[active.id]=0;
    waiting.exchange(active,pending);
    if (unsigned(active.id)<2000) slots[active.id]=uint16_t(&active-objects+1);
    dirty=true;
}

void Scene::refill(Object& slot) {
    if (waiting.take(slot) && slot.id>0 && slot.id<2000)
        slots[slot.id]=uint16_t(&slot-objects+1);
}
void Scene::removeAccessories(int player) {
    for (int i=0;i<10;i++) if (auto* o=waiting.find(65536+10*player+i)) {
        clearMaterials(*o);
        --accessories;
        waiting.erase(o);
    }
    for (auto& o:objects) if (o.id>=0 && o.bone && o.parent==player) {
        clearMaterials(o);
        --accessories;
        o.id=-1;
        refill(o);
        dirty=true;
    }
}
bool Scene::rpc(unsigned code,const uint8_t* p,unsigned n,uint32_t now,const Downloads* dl,ObjectEditor* editor) {
    if (code==169) {
        if (!dl || n!=2) return true;
        const unsigned id=integer(p,2);
        if (id>=2000) return true;
        const int index=findSlot(id);
        auto* obj=index>=0 ? &objects[index] : waiting.find(id);
        if (obj && !obj->noCamera) {
            obj->noCamera=true;
            if (index>=0) dirty=true;
        }
        return true;
    }
    if ((code==122 || code==47) && n!=2) return true;
    if (code==75 && n!=28) return true;
    if (n<2) return false;
    int id=integer(p,2);
    if (code==43) {
        if (n!=20) return true;
        int model=int32_t(integer(p,4));
        float x=real(p+4),y=real(p+8),z=real(p+12),r=real(p+16);
        if (model< -1 || !inWorld(x,y,z) || !(r>=0 && r<=20000)) return true;
        auto& head=heads[model==-1 ? 256 : model&255];
        // Removals last for the connection. Replayed map scripts can only
        // enlarge a sphere at the same centre, never restore part of it.
        for (unsigned i=head;i;) {
            auto& old=removals[i-1];
            if (old.model==model && old.x==x && old.y==y && old.z==z) {
                if (old.r2<r*r) {
                    old.r2=r*r;
                    dirty=true;
                }
                return true;
            }
            i=old.next;
        }
        if (count==unsigned(removals.size()) && !removals.grow()) return true;
        removals[count]={model,x,y,z,r*r,head};
        head=++count;
        dirty=true;
        return true;
    }
    if (code==108 || code==120 || code==121 || code==85) {
        auto* slot=zones.slot(id,code==108 && n>=22);
        if (!slot) return true;
        if (code==108 && n>=22) {
            float x=real(p+2),y=real(p+6),u=real(p+10),v=real(p+14);
            if (fabsf(x)<20000 && fabsf(y)<20000 && fabsf(u)<20000 && fabsf(v)<20000)
                *slot={id,fminf(x,u),fminf(y,v),fmaxf(x,u),fmaxf(y,v),integer(p+18,4)};
        } else if (code==120) slot->id=-1;
        else if (code==85) slot->flashing=false;
        else if (code==121 && n>=6) { slot->flash=integer(p+2,4); slot->flashing=true; }
        return true;
    }
    if (code==113) {
        if (n<7 || id>=1000 || integer(p+2,4)>=10) return true;
        if (n!=((p[6]&128) ? 59u : 7u)) return true;
        id=65536+10*id+integer(p+2,4);
    }
    if (code!=113 && code!=75 && code!=84 && code!=44 && code!=45 && code!=46 && code!=47 && code!=99 && code!=122) return false;
    const int existing=findSlot(id);
    Object* slot=existing>=0 ? objects+existing : nullptr;
    Object candidate{};
    bool deferred=false;
    if (!slot) {
        slot=waiting.find(id);
        deferred=slot!=nullptr;
    }
    if (!slot && (code==44 || code==113)) {
        if (code==113 ? accessories>=MaxAccessories : ordinary>=MaxObjects) return true;
        for (auto& o:objects) if (o.id<0) { slot=&o; break; }
        if (!slot && !waiting.full()) { deferred=true; slot=&candidate; }
    }
    if (!slot) return true;
    auto vector=[&](unsigned offset,float* dst,bool angle=false) {
        if (offset+12>n) return false;
        for (int k=0;k<3;k++) dst[k]=real(p+offset+4*k);
        if (angle) return fabsf(dst[0])<100000 && fabsf(dst[1])<100000 && fabsf(dst[2])<100000;
        return inWorld(dst[0],dst[1],dst[2]);
    };
    // A create can precede the world switch. Keep a registered object's
    // identity while inactive. Rendering and collision reselect its base.
    auto bindModel=[&](Object& object) {
        if (!dl || object.model>=0) return;
        object.custom=object.model;
        const int i=dl->index(object.custom,true);
        object.model=i<0 ? -1 : dl->models[i].base;
    };
    // Only a validated replacement may interrupt an editor. Position and
    // rotation can be echoes of EDIT_RESPONSE_UPDATE. Keep those previews.
    const bool editing=editor && (editor->mode==116 || editor->mode==117) &&
        editor->original.id==id && editor->original.generation==slot->generation;
    const bool interrupt=editing && (code==44 || code==47 || code==75 || code==99 || code==113);
    Object o=*slot;
    if (interrupt || (editing && code==122)) {
        o=editor->original;
        o.noCamera=slot->noCamera;
        memcpy(o.material,slot->material,sizeof o.material);
    }
    // A stop can sit behind a missing ordered packet until after the
    // animation ends. Recover the path for delayed motion edits as well.
    if (o.speed>0 && (code==45 || code==46 || code==75 || code==99 || code==122)) {
        // Ordered delivery can reverse receive ticks. Never sample before
        // the preceding move began, even when replacing it mid-turn.
        if (int32_t(now-o.start)<0) now=o.start;
        if (!o.duration) o.duration=1000.f*objectDistance(o.from,o.to)/o.speed;
    }
    o.sample(now);
    // Movement and rotation updates do not need to initialise 16 material records.
    Material pending[16];
    unsigned entries=0;
    if (code==113) {
        Bits b(p+6,n-6);
        o={};
        if (b.bits(1)) {
            o.id=id;
            o.target=Object::Player;
            o.parent=integer(p,2);
            o.model=int32_t(b.le(4));
            bindModel(o);
            o.bone=b.le(4);
            if (o.model<0 || o.model>65535 || o.bone<1 || o.bone>18) return true;
            for (auto vec:{o.offset,o.rotation,o.scale}) for (int i=0;i<3;i++) {
                uint32_t bits=b.le(4);
                memcpy(vec+i,&bits,4);
                if (!(fabsf(vec[i])<=(vec==o.rotation ? 100000 : 100))) return true;
            }
            unsigned colors[]={b.le(4),b.le(4)};
            if (!b.ok) return true;
            for (int i=0;i<2;i++) if (colors[i]) {
                auto& m=pending[entries++];
                m={};
                m.index=i;
                m.value.kind=1;
                m.value.color=colors[i];
            }
        }
    } else if (code==84) {
        Bits b(p+2,n-2);
        Material m{};
        if (!materialEntry(b,m)) return true;
        if (!o.material[m.index] && !reserveMaterials(Object{},1)) return true;
        store(o,m);
    } else if (code==75) {
        if (!vector(4,o.offset) || !vector(16,o.rotation,true)) return true;
        o.parent=integer(p+2,2);
        if (o.parent>=1000 && o.parent!=65535) return true;
        o.target=o.parent==65535 ? Object::None : Object::Player;
        o.sync=true;
        o.duration=o.speed=0;
    } else if (code==44) {
        o={};
        if (n<40 || !vector(6,o.pos) || !vector(18,o.rot,true)) return true;
        o.id=id;
        o.model=int32_t(integer(p+2,4));
        bindModel(o);
        o.distance=real(p+30);
        o.noCamera=p[34]!=0;
        if (o.model<0 || o.model>65535 || !std::isfinite(o.distance)) return true;
        unsigned car=integer(p+35,2),parent=integer(p+37,2),at=39;
        if (car!=65535 || parent!=65535) {
            if (n<65 || !vector(39,o.offset) || !vector(51,o.rotation,true)) return true;
            o.target=car!=65535 ? Object::Vehicle : Object::Parent;
            o.parent=car!=65535 ? car : parent;
            o.sync=o.target==Object::Vehicle || p[63];
            at=64;
        }
        entries=p[at++];
        if (entries>16) return true;
        Bits b(p+at,n-at);
        for (unsigned i=0;i<entries;i++) {
            pending[i]={};
            if (!materialEntry(b,pending[i])) return true;
        }
    } else if (code==47) { o.id=-1; }
    else if (code==45 || code==46) {
        if (!vector(2,code==45 ? o.pos : o.rot,code==46)) return true;
        if (o.duration) o.restart(now);
        if (!o.duration) o.speed=0;
    } else if (code==122) {
        o.duration=o.speed=0;
        if (editing) {
            // Stop the underlying path at receipt time. The preview stays
            // editable, but cancelling cannot resurrect the moving object.
            editor->original=o;
            return true;
        }
    } else {
        float target[3];
        if (!vector(2,o.pos) || !vector(14,o.to) || !vector(30,target,true)) return true;
        o.speed=real(p+26);
        if (!(o.speed>0 && o.speed<100000)) return true;
        // CObject::Move disables the entire turn if any axis is omitted.
        o.rotating=target[0]>-999 && target[1]>-999 && target[2]>-999;
        if (o.rotating) objectQuaternion(target,o.targetQuat,true);
        o.restart(now);
        if (!std::isfinite(o.duration)) return true;
    }
    if (code==44 || code==113 || code==47) {
        const bool existed=slot->id>=0;
        if (entries && !reserveMaterials(*slot,entries)) return true;
        if (slot==&candidate) {
            if (o.id<0) return true;
            slot=waiting.append(o.id);
            if (!slot) return true;
        }
        auto& total=code==113 ? accessories : ordinary;
        if (existed) { clearMaterials(*slot); --total; }
        if (o.id>=0) {
            ++total;
            o.generation=++generation;
            for (unsigned i=0;i<entries;++i) store(o,pending[i]);
        } else o={};
    }
    if (interrupt) *editor={};
    if (deferred) {
        if (o.id<0) waiting.erase(slot);
        else *slot=o;
        return true;
    }
    *slot=o;
    if (id>0 && id<2000) slots[id]=o.id<0 ? 0 : uint16_t(slot-objects+1);
    if (o.id<0) {
        refill(*slot);
        if (slot->id>=0) slot->sample(now);
    }
    dirty=true;
    return true;
}
const char* Session::Dialog::line(int index) const {
    const char* s=body;
    while (index-->0) {
        s=strchr(s,'\n');
        if (!s) return "";
        ++s;
    }
    return s;
}
// PlayerInitMenu uses fixed 32-byte strings and little-endian 32-bit flags.
// Decode into a temporary so a truncated replacement cannot corrupt a live menu.
bool Session::Menu::decode(const uint8_t* p,unsigned n) {
    if (n<101) return false;
    const uint8_t* end=p+n;
    ++p; // ID was checked by interfaceRpc.
    auto word=[&]() { auto v=integer(p,4); p+=4; return v; };
    auto number=[&]() { auto v=real(p); p+=4; return v; };
    auto field=[&](char* dst) {
        for (int i=0;i<32 && p[i];i++) dst[i]=p[i]<32 ? ' ' : char(p[i]);
        p+=32;
    };
    unsigned two=word();
    if (two>1 || (two && n<105)) return false;
    columns=1+two;
    field(title);
    x=number(); y=number();
    if (!(fabsf(x)<=4096 && fabsf(y)<=4096)) return false;
    for (int c=0;c<columns;c++) {
        width[c]=number();
        if (!(width[c]>=0 && width[c]<=4096)) return false;
    }
    bool enabled=word()!=0;
    for (int i=0;i<Rows;i++) {
        if (word() && enabled) selectable|=1u<<i;
    }
    for (int c=0;c<columns;c++) {
        if (end-p<33) return false;
        field(header[c]);
        int count=*p++;
        if (count>Rows || end-p<32*count) return false;
        // open.mp validates selection against the first column only.
        if (!c) selectable&=(1u<<count)-1;
        if (count>rows) rows=count;
        for (int i=0;i<count;i++) field(cell[c][i]);
    }
    return p==end;
}
void Session::moveMenu(int delta) {
    const auto* m=menu();
    if (m) menuRow=scm::ScriptMenu::nextRow(menuRow,delta,Menu::Rows,
        [m](int row){ return m->enabled(row); });
}
void Session::navigate(int delta) {
    if (dialog.id>=0) {
        if (dialog.list()) {
            if (dialog.rows) dialog.row=(dialog.row+dialog.rows+delta%dialog.rows)%dialog.rows;
        } else {
            // Wrapped lines depend on the HUD width. The layout clamps the last page.
            dialog.row+=delta;
            if (dialog.row<0) dialog.row=0;
            if (dialog.row>4096) dialog.row=4096;
        }
        return;
    }
    if (menu()) return moveMenu(delta);
    navigateLabels(delta);
}
void Session::navigateLabels(int delta) {
    if (!selecting) return;
    if (focus<0 && delta<0) focus=0;
    for (int i=0;i<labels.size();i++) {
        focus=(focus+labels.size()+delta)%labels.size();
        if (labels[focus].id>=0 && labels[focus].selectable) return;
    }
    focus=-1;
}
void Session::clickTextDraw(unsigned id) {
    if (phase<Phase::Joining || phase>Phase::Playing || id>65535) return;
    uint8_t data[]={uint8_t(id),uint8_t(id>>8)};
    rpc(83,data,2);
    if (id==65535) selecting=false;
}
void Session::respond(bool accept,const char* text) {
    if (dialog.id>=0) {
        int item=-1;
        if (dialog.list() && dialog.rows) {
            item=dialog.row;
            text=dialog.line(item+(dialog.style==5));
        } else if (!dialog.input()) text="";
        // Send the displayed first column. Colour markup in user input is literal.
        uint8_t data[134]={uint8_t(dialog.id),uint8_t(dialog.id>>8),uint8_t(accept),
                           uint8_t(item),uint8_t(unsigned(item)>>8)};
        unsigned n=0;
        while (*text && *text!='\r' && *text!='\n' && (dialog.style<4 || *text!='\t') && n<128) {
            if (dialog.list() && *text=='{' && strspn(text+1,"0123456789abcdefABCDEF")==6 && text[7]=='}') {
                text+=8;
                continue;
            }
            data[6+n++]=uint8_t(*text++);
        }
        data[5]=uint8_t(n);
        ++dialogRevision;
        dialog={};
        rpc(62,data,n+6);
    } else if (const auto* m=menu()) {
        if (accept && !m->enabled(menuRow)) return;
        uint8_t row=uint8_t(menuRow);
        menuId=menuRow=-1;
        if (accept) rpc(132,&row,1);
        else rpc(140);
    } else if (selecting) {
        if (accept && focus<0) return;
        unsigned id=accept ? labels[focus].id : 65535;
        clickTextDraw(id);
    }
}
// Keep a bounded max heap. Map and equipment renderers use the same
// camera-relative selection, independent of server creation order.
int Session::nearbyPickups(float x,float y,float z,const Pickup* (&out)[VisiblePickups]) const {
    float distances[VisiblePickups];
    int count=0;
    for (int i=0;i<pickups.size();++i) {
        const auto& p=pickups[i];
        if (p.id<0 || p.type==0 || p.type==13 || (p.inside && p.type!=1)) continue;
        const float dx=x-p.x,dy=y-p.y,dz=z-p.z,d=dx*dx+dy*dy+dz*dz;
        if (d>90*90) continue;
        int k=0;
        if (count<VisiblePickups) {
            k=count++;
            while (k && d>distances[(k-1)/2]) {
                const int parent=(k-1)/2;
                out[k]=out[parent]; distances[k]=distances[parent]; k=parent;
            }
        } else {
            if (d>=distances[0]) continue;
            while (2*k+1<count) {
                int child=2*k+1;
                if (child+1<count && distances[child+1]>distances[child]) ++child;
                if (d>=distances[child]) break;
                out[k]=out[child]; distances[k]=distances[child]; k=child;
            }
        }
        out[k]=&p;
        distances[k]=d;
    }
    return count;
}
void Session::collect(float x,float y,float z,bool driving) {
    if (phase!=Phase::Playing || health<=0 || spectating) { contact={}; return; }
    const float dx=x-contact.x,dy=y-contact.y,dz=z-contact.z;
    const float length2=dx*dx+dy*dy+dz*dz;
    const unsigned elapsed=now-contact.stamp;
    const float limit=1.5f+elapsed*(driving ? .18f : .025f);
    const bool sweep=contact.valid && contact.area==unsigned(world.interior) &&
        contact.car==riding && contact.driving==driving && elapsed<=250 &&
        length2>.00001f && length2<=limit*limit;
    auto touches=[&](float px,float py,float pz,bool path) {
        float a=x-px,b=y-py,c=z-pz;
        if (path && sweep) {
            const float t=fminf(1,fmaxf(0,(a*dx+b*dy+c*dz)/length2));
            a-=t*dx; b-=t*dy; c-=t*dz;
        }
        return a*a+b*b+c*c<2.25f;
    };
    contact={x,y,z,now,unsigned(world.interior),riding,true,driving};
    // Death money is local. It never sends a server pickup ID (RPC 131).
    for (auto& d:cashDrops) if (d.amount && d.virtualWorld==downloads.world && d.interior==world.interior && touches(d.x,d.y,d.z,false)) {
        money+=d.amount;
        d={};
    }
    for (int i=0;i<pickups.size();i++) {
        auto& v=pickups[i];
        if (v.id<0 || v.droppedBy>=0 || v.type==0 || v.type==13) continue;
        // CPickupPool::SendNotification debounces normal pickup hooks
        // for 15 process steps. Vehicle pickups use a separate path.
        const bool scripted=v.type==1;
        if (v.cooldown) {
            if (!scripted) --v.cooldown;
            else if (now-v.lastReport>=3000) v.cooldown=0;
        }
        // CPickup::Update allows bribes in a vehicle as well as on foot.
        if (v.type==14 ? driving : (!driving || v.model==1247)) {
            if ((scripted || !v.inside) && !v.cooldown && touches(v.x,v.y,v.z,!v.fresh)) v.pending=true;
            v.inside=touches(v.x,v.y,v.z,false);
        } else v.inside=false;
        v.fresh=false;
        // Preserve a fast crossing even when all reliable slots are busy.
        // Deleting or replacing this pickup cancels its unsent contact.
        if (v.pending && !usedOut && available()) {
            uint8_t data[]={uint8_t(v.id),uint8_t(v.id>>8),0,0};
            rpc(131,data,4);
            if (!live()) return;
            v.pending=false;
            if (scripted) {
                v.lastReport=now;
                v.cooldown=1;
            } else if (v.type!=14) v.cooldown=15;
        }
    }
}
#ifdef MP_STRINGS
template<size_t N> static bool compressedText(Bits& b,char (&dst)[N],unsigned& used) {
    unsigned count=b.compact(2),node=510;
    if (!b.ok || count>b.size-b.pos) return false;
    while (count--) {
        node=mpTree[node-256][b.bits(1)];
        if (node<256) {
            if (used==N-1) return false;
            if (node && node!='\r') dst[used++]=char(node);
            node=510;
        }
    }
    dst[used]=0;
    return true;
}
#endif

const char* animationName(unsigned index) {
#ifdef MP_ANIMATIONS
    if (index<sizeof mpAnimations/sizeof *mpAnimations) return mpAnimations[index];
#else
    (void)index;
#endif
    return "";
}

Session::Actor* Session::findActor(int number) {
    if (unsigned(number)<1000) for (auto& a:actors) if (a.id==number) return &a;
    return nullptr;
}
void Session::actorRpc(unsigned code,const uint8_t* p,unsigned n) {
    if (n<2) return;
    int number=integer(p,2);
    if (number>=1000) return;
    auto* a=findActor(number);
    if (code==171) {
        if (n!=27) return;
        Spawn pos{real(p+6),real(p+10),real(p+14),real(p+18),integer(p+2,4)};
        float hp=real(p+22);
        if (!validSkin(pos.skin,&downloads) || !inWorld(pos.x,pos.y,pos.z) ||
            !std::isfinite(pos.angle) || !std::isfinite(hp)) return;
        if (a) retireTarget(3,number);
        if (!a) for (auto& slot:actors) if (slot.id<0) { a=&slot; break; }
        if (a) *a={number,pos,fmaxf(0,hp),p[26]!=0,{},++actorRevision};
    } else if (a) {
        if (code==172 && n==2) { retireTarget(3,number); *a={}; }
        else if (code==175 && n==6 && std::isfinite(real(p+2))) a->pos.angle=real(p+2);
        else if (code==176 && n==14 && inWorld(real(p+2),real(p+6),real(p+10))) {
            a->pos.x=real(p+2); a->pos.y=real(p+6); a->pos.z=real(p+10);
        } else if (code==178 && n==6 && std::isfinite(real(p+2))) {
            const float next=fmaxf(0,real(p+2));
            // Never carry a death pose or its hit volumes into a new life.
            if (!a->health && next>0) a->revision=++actorRevision;
            a->health=next;
            if (!a->health) a->action={};
        }
    }
}
void Session::answerAudio(bool allow) {
    if (!stream.ask) return;
    stream.ask=false;
    if (allow) strcpy(allowedAudio,stream.origin);
    else {
        denyAudio=true;
        stream={};
    }
    stream.changed=true;
}

void Session::TextLabels::remove(unsigned id) {
    if (id>=Limit || !slots[id]) return;
    auto& item=items[slots[id]-1];
    mem::free(item.text);
    auto& last=items[--count];
    if (&item!=&last) {
        item=last;
        slots[item.id]=slots[id];
    }
    slots[id]=0;
    last={};
}

void Session::TextLabels::reset() {
    while (count) remove(items[count-1].id);
    items.release();
}

void Session::TextLabels::set(Text3D label,const char* text,unsigned length) {
    if (unsigned(label.id)>=Limit) return;
    auto& index=slots[label.id];
    if (!index && count==unsigned(items.size()) && !items.grow()) return;
    // Keep the previous label intact on allocation failure. A repeated
    // update of the same length or shorter can reuse the existing string.
    char* old=index ? items[index-1].text : nullptr;
    label.text=old;
    if (!old || strlen(old)<length) {
        label.text=static_cast<char*>(mem::alloc(length+1,mem::TAG_HUD));
        if (!label.text) return;
        mem::free(old);
    }
    memcpy(label.text,text,length+1);
    if (!index) index=uint16_t(++count);
    items[index-1]=label;
}

bool Session::interfaceRpc(unsigned code,const uint8_t* p,unsigned n) {
    if (code==50) {
        // A server command is untrusted text. Never replay it as user input.
        if (n>4 && n<=132 && integer(p,4)==n-4 && !memchr(p+4,0,n-4))
            chatLine("Server",p+4,n-4,0xffca72);
        return true;
    }
    if (code==97) {
        // A legacy drop belongs to a player. RPC 63 uses a separate ID space.
        if (n==1) {
            if (auto* v=pickups.slot(65536+p[0],false)) *v={};
        }
        return true;
    }
    if (code==102) {
        // Legacy RakNetStatisticsStruct with four priority queues, 32-bit
        // counters and a trailing double + RakNetTime (optional tail padding).
        if (n==196 || n==200) {
            auto word=[&](unsigned i) { return unsigned(integer(p+i*4,4)); };
            serverStats={word(28),word(35),word(21),word(42),word(43),now,true};
        }
        return true;
    }
    if (code==112) {
        if (n!=30 || reportCount>=4) return true;
        unsigned who=integer(p,2),car=integer(p+2,4),model=integer(p+6,4),crime=integer(p+14,4);
        float x=real(p+18),y=real(p+22),z=real(p+26);
        if (who<1000 && car<=1 && (!car || (model>=400 && model<=611)) &&
            crime>=2 && crime<=22 && inWorld(x,y,z))
            reports[reportCount++]={who,car ? model : 0u,unsigned(integer(p+10,4)),crime,x,y,z};
        return true;
    }
    if (code==123) {
        if (n>=3 && p[2]<=16 && n==3u+p[2]) if (auto* v=incomingCar(integer(p,2))) {
            memcpy(v->plate,p+3,p[2]);
            v->plate[p[2]]=0;
        }
        return true;
    }
    if (code==33) {
        if (n==32) {
            memcpy(shopName,p,32);
            shopName[32]=0;
            shopChanged=true;
        }
        return true;
    }
    if (code==65) {
        if (n==3) if (auto* v=incomingCar(integer(p,2)); v && v->interior!=p[2]) {
            v->interior=p[2];
            if (v->locomotive()) for (unsigned n=1;n<=3;n++)
                if (auto* coach=incomingCar(v->id+n); coach && coach->trainHead==v->id)
                    coach->interior=v->interior;
            streamTick=0;
            scene.dirty=true;
        }
        return true;
    }
    if (code==76 || code==77 || code==78) {
        if (!n || p[0]>=sizeof menus/sizeof menus[0]) return true;
        int id=p[0];
        if (code==76) {
            Menu next{};
            if (!next.decode(p,n)) return true;
            menus[id]=next;
            if (menuId!=id) return true;
        } else if (n!=1) return true;
        else if (code==78) {
            if (menuId==id) menuId=menuRow=-1;
            return true;
        }
        if (menus[id].columns) {
            menuId=id;
            menuRow=-1;
            moveMenu(1);
        }
        return true;
    }
    if (code==42) {
        stream={};
        stream.changed=true;
        return true;
    }
    if (code==41) {
        if (denyAudio || n<18 || !p[0] || n!=unsigned(p[0])+18) return true;
        Stream next{};
        for (unsigned i=0;i<p[0];i++) {
            unsigned char c=p[i+1];
            if (c<=32 || c>=127 || c=='\\') return true;
            next.url[i]=char(c);
        }
        if (!streamOrigin(next.url,next.origin)) return true;
        const auto* v=p+1+p[0];
        next.x=real(v); next.y=real(v+4); next.z=real(v+8); next.range=real(v+12);
        next.spatial=v[16]!=0;
        if (next.spatial && (!inWorld(next.x,next.y,next.z) ||
            !(next.range>0 && std::isfinite(next.range)))) return true;
        next.ask=strcmp(allowedAudio,next.origin)!=0;
        next.changed=true;
        stream=next;
        return true;
    }
    if (code==56 || code==144) {
        if (!n || p[0]>=100) return true;
        if (code==144 && n==1) icons[p[0]]={};
        else if (code==56 && n==19 && p[13]<=64 && p[18]<=3 && inWorld(real(p+1),real(p+5),real(p+9)))
            icons[p[0]]={real(p+1),real(p+5),real(p+9),integer(p+14,4),p[13],p[18]};
        return true;
    }
    if (code==59) {
        if (n<15 || n!=15u+p[14]) return true;
        auto* r=incomingPeer(integer(p,2));
        float range=real(p+6);
        if (!r || !std::isfinite(range) || range<0) return true;
        auto& b=r->bubble;
        b={integer(p+2,4)|255u,range,now,integer(p+10,4)};
        if (b.duration) world_text::wrap(b.text,p+15,p[14]);
        return true;
    }
    if (code==73) {
        if (n<12) return true;
        unsigned style=integer(p,4),length=integer(p+8,4);
        // ScrDisplayGametext validates the payload before CGame::DisplayGameText
        // issues CLEAR_PRINTS (00BE). Independent server TextDraws stay visible.
        if (style>=7 || !length || length>200 || length!=n-12) return true;
        for (auto& old:banners) old.text[0]=0;
        auto& line=banners[style];
        line={now,integer(p+4,4)};
        if (line.duration) memcpy(line.text,p+12,length);
        return true;
    }
    if (code==16) {
        if (n==16 && soundCount<16 && integer(p,4)<=45400 && inWorld(real(p+4),real(p+8),real(p+12)))
            sounds[soundCount++]={integer(p,4),real(p+4),real(p+8),real(p+12)};
        return true;
    }
    if ((code==36 || code==58) && n>=2) {
        int key=integer(p,2);
        if (unsigned(key)>=TextLabels::Limit) return true;
        if (code==58) { text3d.remove(key); return true; }
#ifdef MP_STRINGS
        if (n<28) return true;
        Text3D l{};
        l.id=key; l.rgba=integer(p+2,4);
        l.x=real(p+6); l.y=real(p+10); l.z=real(p+14); l.range=real(p+18);
        l.los=p[22]!=0;
        l.player=integer(p+23,2); l.vehicle=integer(p+25,2);
        Bits bits(p+27,n-27);
        char text[1025];
        unsigned used=0;
        if (std::isfinite(l.x+l.y+l.z) && l.range>=0 && std::isfinite(l.range) &&
            compressedText(bits,text,used)) text3d.set(l,text,used);
#endif
        return true;
    }
    if (code==88 && n==1) {
        if (!(p[0]<=8 || (p[0]>=10 && p[0]<=13) || (p[0]>=20 && p[0]<=25) || p[0]==68)) return true;
        // CLocalPlayer::SetSpecialAction treats 13 as a command.
        // The avatar plays PHONE_OUT while GetSpecialAction reports zero.
        if (p[0]==13) {
            if (action.special==11) action={};
            return true;
        }
        if (riding && (p[0]==11 || p[0]==68 || (p[0]>=20 && p[0]<=23))) return true;
        if (action.special==p[0] && p[0] && (action.holding() || !*action.name)) return true;
        action={};
        action.start=now;
        action.special=p[0];
        if (action.holding()) { gear.selected=0; gearChanged=true; }
        return true;
    }
    if ((code==86 || code==87 || code==173 || code==174) && n>=2) {
        unsigned who=integer(p,2);
        auto* actor=code>=173 ? findActor(who) : nullptr;
        auto* remote=code<173 ? incomingPeer(who) : nullptr;
        if (code>=173 ? !actor : (who!=id && !remote)) return true;
        Action a{};
        if (code==86 || code==173) {
            Bits b(p+2,n-2);
            unsigned used=0;
            for (int field=0;field<2;field++) {
                unsigned len=b.le(1);
                if (!len || len>(field ? 48u : 27u)) return true;
                if (field) a.name[used++]=':';
                while (len--) {
                    unsigned c=b.le(1);
                    if (c<32 || c>126 || c=='/' || c==92 || c==':') return true;
                    a.name[used++]=char(c>='a' && c<='z' ? c-32 : c);
                }
            }
            uint32_t word=b.le(4);
            memcpy(&a.delta,&word,4);
            a.loop=b.bits(1); a.lockX=b.bits(1); a.lockY=b.bits(1); a.freeze=b.bits(1);
            a.duration=b.le(4); a.start=now;
            if (!b.ok || !std::isfinite(a.delta)) return true;
            for (unsigned i=1;*animationName(i);i++) if (!strcmp(a.name,animationName(i))) { a.index=i; break; }
        }
        if (actor) {
            // CActor::PerformAnimation rejects this library before loading it.
            if ((code==174 && n!=2) || !actor->health || !strncmp(a.name,"SEX:",4)) return true;
            actor->action=a;
        }
        else if (remote) {
            remote->action=a;
            remote->animation=remote->animationFlags=0;
            remote->gait=Remote::Gait::None;
        }
        else action=a;
        return true;
    }
    if (code==61 && n>=2) {
        int id=integer(p,2);
        if (id>=32768) { ++dialogRevision; dialog={}; return true; }
#ifdef MP_STRINGS
        if (n<6 || p[2]>5) return true;
        Dialog d{};
        d.id=id; d.style=p[2];
        unsigned at=3;
        for (char* s:{d.title,d.yes,d.no}) {
            if (at>=n) return true;
            unsigned len=p[at++];
            if (len>n-at) return true;
            memcpy(s,p+at,len);
            at+=len;
        }
        Bits b(p+at,n-at);
        unsigned used=0;
        if (!compressedText(b,d.body,used)) return true;
        if (d.list()) {
            // CDialog::PopulateList/PopulateTable omit empty item lines.
            // Compact in place so rendering, keyboard selection and RPC 62
            // all use the same row index. Preserve the table header.
            char* out=d.body;
            const char* row=d.body;
            bool header=d.style==5;
            bool emitted=false;
            while (*row) {
                const char* end=row+strcspn(row,"\n");
                const char* next=*end ? end+1 : end;
                if (end!=row || header) {
                    if (emitted) *out++='\n';
                    emitted=true;
                    const size_t len=end-row;
                    memmove(out,row,len);
                    out+=len;
                    if (!header) ++d.rows;
                }
                header=false;
                row=next;
            }
            *out=0;
        } else {
            for (unsigned i=0;i<used;i++) if (!i || d.body[i-1]=='\n') ++d.rows;
        }
        ++dialogRevision;
        dialog=d;
#endif
        return true;
    }
    if ((code==134 || code==135 || code==105) && n>=2) {
        int id=integer(p,2),slot=-1;
        if (id>=MaxLabels) return true;
        for (int i=0;i<labels.size();i++) {
            if (labels[i].id==id) { slot=i; break; }
            if (code==134 && slot<0 && labels[i].id<0) slot=i;
        }
        if (slot<0) {
            slot=labels.size();
            if (code!=134 || n<67 || !labels.grow()) return true;
        }
        auto& l=labels[slot];
        if (code==135) l={};
        else {
            unsigned off=code==134 ? 65 : 2;
            if (n<off+2) return true;
            unsigned size=integer(p+off,2);
            if (size>n-off-2 || size>=sizeof l.text) return true;
            if (code==134) {
                float x=real(p+35),y=real(p+39),w=real(p+3),h=real(p+7);
                float right=real(p+15),bottom=real(p+19);
                if (!(fabsf(x)<4096 && fabsf(y)<4096 && fabsf(w)<256 && fabsf(h)<256 &&
                      fabsf(right)<8192 && fabsf(bottom)<8192)) return true;
                float rx=real(p+45),ry=real(p+49),rz=real(p+53),zoom=real(p+57);
                if (p[33]==5 && !(fabsf(rx)<1e6f && fabsf(ry)<1e6f && fabsf(rz)<1e6f &&
                                   zoom>0 && zoom<1e6f)) return true;
                l.background=integer(p+29,4);
                l.model=integer(p+43,2);
                l.rotation[0]=rx; l.rotation[1]=ry; l.rotation[2]=rz; l.zoom=zoom;
                l.primary=int16_t(integer(p+61,2)); l.secondary=int16_t(integer(p+63,2));
                l.id=id; l.x=x; l.y=y; l.w=w; l.h=h;
                l.right=right; l.bottom=bottom;
                l.flags=p[2]; l.colour=integer(p+11,4); l.box=integer(p+23,4);
                l.shadow=p[27]; l.outline=p[28]; l.style=p[33]; l.selectable=p[34]!=0;
            }
            memcpy(l.text,p+off+2,size);
            l.text[size]=0;
        }
        if (selecting && (focus<0 || !labels[focus].selectable)) navigateLabels(1);
        return true;
    }
    if (code==83 && n>=5) {
        Bits b(p,n);
        selecting=b.bits(1);
        highlight=b.le(4)>>8;
        focus=-1;
        navigateLabels(1);
        return true;
    }
    if (code==37 || code==39) { if (!n) checkpoints[code==39]={}; return true; }
    if (code==107 || code==38) {
        bool race=code==38;
        if (n!=(race ? 29u : 16u)) return true;
        p+=race;
        Marker v{};
        v.id=race; v.type=race ? p[-1] : 2; v.created=now;
        v.x=real(p); v.y=real(p+4); v.z=real(p+8);
        if (race) {
            v.nextX=real(p+12); v.nextY=real(p+16); v.nextZ=real(p+20);
            if (!inWorld(v.nextX,v.nextY,v.nextZ)) return true;
        }
        v.radius=real(p+(race ? 24 : 12));
        if (inWorld(v.x,v.y,v.z) && v.valid()) checkpoints[race]=v;
        return true;
    }
    if ((code==95 && n==24) || (code==63 && n==4)) {
        unsigned id=integer(p,4);
        if (id>65535) return true;
        if (code==63) {
            if (auto* slot=pickups.slot(id,false)) *slot={};
        } else if (inWorld(real(p+12),real(p+16),real(p+20))) {
            if (auto* slot=pickups.slot(id,true))
                *slot={int(id),int(integer(p+4,4)),int(integer(p+8,4)),real(p+12),real(p+16),real(p+20)};
        }
        return true;
    }
    return false;
}
// The object wire format uses a single player-object bit before the ID.
// Attached slot colours arrive as ABGR and go back as ARGB.
static void writeVector(Bits& b,const float* v) {
    for (int k=0;k<3;k++) {
        uint32_t word;
        memcpy(&word,v+k,4);
        b.le(4,word);
    }
}
void Session::sendEdit(bool local,unsigned object,unsigned response,const float* pos,const float* rot) {
    if (phase!=Phase::Playing || object>=65535 || response>2) return;
    for (int i=0;i<3;i++) if (!std::isfinite(pos[i]) || !std::isfinite(rot[i])) return;
    uint8_t data[31]{};
    Bits b(data,sizeof data);
    b.bits(1,local);
    b.le(2,object);
    b.le(4,response);
    writeVector(b,pos);
    writeVector(b,rot);
    rpcBits(117,data,b.pos);
}
void Session::sendAccessory(unsigned response,unsigned index,int model,int bone,const float* pos,const float* rot,const float* scale) {
    if (phase!=Phase::Playing || index>=10 || response>1 || bone<1 || bone>18 ||
        (unsigned(model)>65535 && (model>=0 || downloads.base(model)<0))) return;
    for (int i=0;i<3;i++)
        if (!std::isfinite(pos[i]) || !std::isfinite(rot[i]) || !std::isfinite(scale[i])) return;
    uint8_t data[60]{};
    Bits b(data,sizeof data);
    b.le(4,response); b.le(4,index); b.le(4,model); b.le(4,bone);
    writeVector(b,pos); writeVector(b,rot); writeVector(b,scale);
    unsigned colors[2]{};
    const int slot=scene.findSlot(65536+10*id+index);
    if (slot>=0) for (int i=0;i<2;++i) {
        auto h=scene.objects[slot].material[i];
        if (h) colors[i]=scene.materials[h-1].value.color;
    }
    for (unsigned c:colors) b.le(4,(c&0xff00ff00)|((c&255)<<16)|((c>>16)&255));
    rpc(116,data,sizeof data);
}
void Session::closeEditor(bool restore) {
    if (!editor.mode) return;
    if (restore && editor.mode!=27 && editor.slot>=0) {
        auto& o=scene.objects[editor.slot];
        if (o.id==editor.original.id && o.generation==editor.original.generation) {
            // Preserve material and camera flags received during a transform edit.
            editor.original.noCamera=o.noCamera;
            memcpy(editor.original.material,o.material,sizeof o.material);
            o=editor.original;
            o.sample(now);
            scene.dirty=true;
        }
    }
    editor={};
}
void Session::chooseObject(int slot,const float pos[3]) {
    if (editor.mode!=27 || unsigned(slot)>=Scene::Capacity) return;
    const auto& o=scene.objects[slot];
    if (unsigned(o.id)>=65535) return;
    uint8_t data[22]{};
    Bits b(data,sizeof data);
    // CreateObject carries no scope bit. open.mp resolves scope from ID and model.
    b.le(4,1); b.le(2,o.id); b.le(4,o.custom ? o.custom : o.model);
    writeVector(b,pos);
    rpc(27,data,sizeof data);
    closeEditor(false);
}
void Session::changeObject(int direction) {
    auto& e=editor;
    if ((e.mode!=116 && e.mode!=117) || e.slot<0) return;
    auto& o=scene.objects[e.slot];
    if (o.id!=e.original.id || o.generation!=e.original.generation) return closeEditor(false);
    bool attached=e.mode==116;
    float* pos=attached || o.target ? o.offset : o.pos;
    float* rot=attached || o.target ? o.rotation : o.rot;
    int group=e.axis/3;
    float& value=(group==0 ? pos : group==1 ? rot : o.scale)[e.axis%3];
    float step=group==1 ? 5.f : attached ? .01f : .1f;
    float next=value+direction*(e.fine ? step*.1f : step);
    if (group==2 && next<.001f) return;
    if (fabsf(next)>(group==1 ? 100000.f : attached ? 100.f : 20000.f)) return;
    value=next;
    scene.dirty=true;
    if (!attached) sendEdit(e.local,o.id,2,pos,rot);
}
void Session::finishObject(bool save) {
    auto& e=editor;
    if (!e.mode) return;
    if (e.mode==27 || e.slot<0 || scene.objects[e.slot].id!=e.original.id ||
        scene.objects[e.slot].generation!=e.original.generation) return closeEditor(false);
    const auto& o=save ? scene.objects[e.slot] : e.original;
    if (e.mode==116) sendAccessory(save,o.id-65536-10*id,o.custom ? o.custom : o.model,o.bone,o.offset,o.rotation,o.scale);
    else sendEdit(e.local,o.id,save,o.target ? o.offset : o.pos,o.target ? o.rotation : o.rot);
    closeEditor(!save);
}
// ClientCheck 0x48 returns the low 32 bits of platform uptime in ms.
// No server-supplied value is interpreted as a pointer.
static bool uptimeMs(uint32_t& ms) {
#if defined(__3DS__)
    uint64_t ticks=svcGetSystemTick();
    ms=uint32_t(ticks/SYSCLOCK_ARM11*1000 + ticks%SYSCLOCK_ARM11*1000/SYSCLOCK_ARM11);
#elif defined(__vita__)
    auto us=sceKernelGetSystemTimeWide();
    if (us<0) return false;
    ms=uint32_t(us/1000);
#elif defined(__unix__) && defined(CLOCK_MONOTONIC)
    timespec ts{};
#ifdef CLOCK_BOOTTIME
    if (clock_gettime(CLOCK_BOOTTIME,&ts)) return false;
#else
    if (clock_gettime(CLOCK_MONOTONIC,&ts)) return false;
#endif
    ms=uint32_t(ts.tv_sec)*1000u+uint32_t(ts.tv_nsec/1000000);
#else
    (void)ms;
    return false;
#endif
    return true;
}
void Session::onRpc(unsigned code, const uint8_t *p, unsigned n,int serial) {
    if (code==48 || code==179 || code==180 || code==183 || code==185) {
        if (config.dl && live() && phase>=Phase::Joining) {
            const auto previous=downloads.world;
            if (auto why=downloads.receive(code,p,n,config,now)) fail(why);
            else if (previous!=downloads.world) {
                resetSpatialState();
                for (auto& score:scores) score.markerKnown=score.marked=false;
                visibility.snapshot=false;
            }
        }
        return;
    }
    // 0.3.DL ScrRpc64 consumes a WORD and ScrRpc125 has no side effects.
    // RakNet has already isolated their payloads.
    if (code==64 || code==125) return;
    if (code==92 || code==150) {
        if (!config.dl || n!=4 || phase!=Phase::Playing || wasted) return;
        const int value=int32_t(integer(p,4));
        if (code==92) cameraDrunk=scm::drunkenness(value);
        else steering.set(value);
        return;
    }
    if (code==151) {
        if (!config.dl || phase!=Phase::Playing) return;
        code=97; // ScrDestroyWeaponPickup also uses the one-byte owner ID.
    }
    // Normalize the DL layout while preserving registered custom skin IDs.
    uint8_t stock[64]{};
    if (config.dl) {
        auto useCustom=[&](unsigned offset,const uint8_t* custom) {
            int id=int32_t(integer(custom,4));
            if (id>=20001 && id<=30000 && downloads.base(id)>=0)
                memcpy(stock+offset,custom,4);
        };
        unsigned at=code==32 ? 7 : code==171 ? 6 : code==68 ? 5 : code==128 && n && p[0] ? 6 : 0;
        if (at) {
            if (n<at+4 || n-4>sizeof stock) return;
            memcpy(stock,p,at);
            useCustom(at-4,p+at);
            memcpy(stock+at,p+at+4,n-at-4);
            n-=4;
            p=stock;
        } else if (code==153) {
            if (n!=10) return;
            memcpy(stock,p,2);
            memcpy(stock+4,p+2,4);
            useCustom(4,p+6);
            p=stock;
            n=8;
        }
    }
    if (code==103) {
        if (!live() || phase<Phase::Joining || n!=9) return;
        uint32_t value=0;
        if (p[0]==72) {
            if (!uptimeMs(value)) return;
        } else if (p[0]==2) {
            if (phase!=Phase::Playing || spectating || !physicalFlags || !physicalFlags(value)) return;
        } else {
            // No GTA/SA-MP process image (5/69) or original in-memory
            // CBaseModelInfo/CColModel objects (70/71) in native builds.
            return;
        }
        uint8_t response[]={p[0],uint8_t(value),uint8_t(value>>8),uint8_t(value>>16),uint8_t(value>>24),0};
        rpc(103,response,sizeof response);
        return;
    }
    if (code==40 && !n && phase>=Phase::Joining && live()) {
        resetGame();
        restarting=true;
        phase=Phase::Joining;
        started=now;
        return;
    }
    if (code==60 && n==4) {
        // CGame::SetTimer ignores updates while the game clock runs.
        if (!world.ticking) {
            clockOffset=(integer(p,4)&0x3fffffffu)-now;
            timerSynced=true;
        }
        return;
    }
    if (code==28) return closeEditor(true);
    if (phase==Phase::Playing && code==27) {
        closeEditor(true);
        editor.mode=27;
        return;
    }
    if (phase==Phase::Playing && (code==116 || code==117)) {
        Bits b(p,n);
        bool local=code==117 && b.bits(1);
        unsigned number=b.le(code==117 ? 2 : 4);
        if (!b.ok || (code==116 && number>=10)) return;
        int object=code==116 ? int(65536+10*id+number) : int(number);
        closeEditor(true);
        int i=activateObject(object);
        if (i>=0) {
            auto& o=scene.objects[i];
            o.sample(now);
            editor.mode=code;
            editor.local=local;
            editor.slot=i;
            editor.original=o;
            o.duration=o.speed=0;
        }
        return;
    }
    if (code==17 && n==16) {
        WorldSettings::Bounds b{real(p),real(p+4),real(p+8),real(p+12)};
        if (b.xmin<b.xmax && b.ymin<b.ymax && b.xmin>=-WorldLimit && b.xmax<=WorldLimit &&
            b.ymin>=-WorldLimit && b.ymax<=WorldLimit) world.bounds=b;
        return;
    }
    if (code==146 && n==4) {
        float value=real(p);
        if (fabsf(value)<=1.f) world.gravity=value;
        return;
    }
    if ((code==104 || code==167) && n==1) {
        (code==104 ? world.stunts : world.ghost)=(p[0]&128)!=0;
        return;
    }
    if ((code==90 && n==12) || (code==91 && n==13)) {
        if (code==91 && (p[0]>1 || !riding || seat)) return;
        if (wasted || spectating || (code==90 && (riding || !controllable))) return;
        const auto* v=p+(code==91);
        Velocity next{real(v)*50,real(v+4)*50,real(v+8)*50,riding,true,now};
        if (fabsf(next.x)<=200 && fabsf(next.y)<=200 && fabsf(next.z)<=200)
            (code==90 ? launch : *p ? angular : linear)=next;
        return;
    }
    if (code==79 && n==20) {
        Blast b{real(p),real(p+4),real(p+8),real(p+16),integer(p+12,4)};
        if (blastCount<16 && inWorld(b.x,b.y,b.z) && b.type<=12 &&
            b.radius>=0 && std::isfinite(b.radius)) blasts[blastCount++]=b;
        return;
    }
    if (code==156) {
        if (n==1) changeInterior(p[0]);
        return;
    }
    if (code==133 && n==1) { world.wanted=p[0]>6 ? 6 : p[0]; return; }
    if (code==111 && n>=1) { world.widescreen=p[0]!=0; return; }
    if (code==152 && n==1) { world.setWeather(p[0]); return; }
    if (code==30 && n==1) { world.ticking=p[0]!=0; return; }
    if (code==29 && n==2 && p[0]<24 && p[1]<60) {
        world.hour=p[0];
        world.minute=p[1];
        world.timeChanged=true;
        return;
    }
    // ScrSetWorldTime only changes the held hour. ScrToggleClock takes
    // a fresh snapshot when the running clock stops.
    if (code==94 && n==1 && p[0]<24 && !world.ticking) {
        world.hour=p[0];
        world.timeChanged=true;
        return;
    }
    if (code==55 && n>=5) {
        unsigned killer=integer(p,2),victim=integer(p+2,2);
        if (victim>=1000 || (killer>=1000 && killer!=65535)) return;
        // CDeathWindow::AddEntry snapshots names and colours before ID reuse.
        for (int i=0;i<4;i++) deaths[i]=deaths[i+1];
        auto& line=deaths[4];
        line={};
        auto snapshot=[&](unsigned who,char (&name)[25],uint32_t& rgb) {
            rgb=scores[who].rgb;
            if (*nickname(who)) snprintf(name,sizeof name,"%.24s",nickname(who));
            else snprintf(name,sizeof name,"ID %u",who);
        };
        if (killer!=65535) snapshot(killer,line.killer,line.killerRGB);
        snapshot(victim,line.victim,line.victimRGB);
        line.weapon=p[4];
        return;
    }
    if (code==74) { forceClass=true; return; }
    if (code==15 && n>=1) {
        controllable=p[0]!=0;
        if (!controllable) {
            resetKeys();
            trigger=sight=false;
            launch={};
        }
        return;
    }
    const bool staged=phase>=Phase::Joining && phase<=Phase::Spawning;
    if (code==80 && n>=3) {
        unsigned who=integer(p,2);
        if (who<1000) scores[who].hiddenTag=!p[2];
        return;
    }
    if (code==170 && n) {
        visibility.targeting=(p[0]&128)!=0;
        visibility.sent=false;
        return;
    }
    if ((staged || phase==Phase::Playing) && code==81 && n>=2) {
        int object=integer(p,2);
        if (activateObject(object)>=0) {
            scene.dirty=true;
            preview.object=object;
            preview.positionTrack={};
            watch={};
        }
        return;
    }
    if ((staged || phase==Phase::Playing) && code==82 && n>=30) {
        // InterpolateCamera starts with a single bit, then two unaligned vectors.
        Bits b(p,n);
        bool eye=b.bits(1);
        auto value=[&]() { auto word=b.le(4); float f; memcpy(&f,&word,4); return f; };
        Spawn from{value(),value(),value()},to{value(),value(),value()};
        unsigned duration=b.le(4);
        b.le(1);
        if (!b.ok || !duration || duration>0x7fffffff || !inWorld(from.x,from.y,from.z) ||
            !inWorld(to.x,to.y,to.z)) return;
        if (eye) preview.object=-1;
        (eye ? preview.positionTrack : preview.lookTrack)={from,to,now,duration};
        (eye ? preview.eye : preview.target)=from;
        (eye ? preview.camera : preview.look)=true;
        watch={};
        return;
    }
    if ((staged || phase==Phase::Playing) && (code==157 || code==158 || code==162)) {
        if (code==162) {
            preview.object=-1;
            preview.camera=preview.look=false;
            preview.positionTrack=preview.lookTrack={};
            watch={};
        }
        else if (n>=12 && inWorld(real(p),real(p+4),real(p+8))) {
            Spawn point{real(p),real(p+4),real(p+8)};
            watch={};
            (code==157 ? preview.positionTrack : preview.lookTrack)={};
            if (code==157) { preview.object=-1; preview.eye=point; preview.camera=true; }
            else {
                // CAMERA_MOVE blends from the last displayed look-at target.
                if (preview.look && n>=13 && p[12]==1)
                    preview.lookTrack={preview.target,point,now,500};
                else preview.target=point;
                preview.look=true;
            }
        }
        return;
    }
    if (staged && (code==12 || code==13) && n>=12 && inWorld(real(p),real(p+4),real(p+8))) {
        preview.actor.x=real(p);
        preview.actor.y=real(p+4);
        preview.actor.z=real(p+8);
        preview.position=true;
        preview.findZ=code==13;
        findStarted=now;
        return;
    }
    if (staged && code==19 && n>=4 && std::isfinite(real(p))) {
        preview.actor.angle=fmodf(real(p),360);
        preview.heading=true;
        return;
    }
    // CGame::IncreasePlayerMoney (0109). Keep the 32-bit wire balance,
    // including debt, separate from RPC 155 scoreboard points.
    if (code==18 && n==4) { money+=integer(p,4); return; }
    if (code==20 && !n) { money=0; return; }
    if (code==35 && n>=4) {
        unsigned level=integer(p,4);
        cameraDrunk=-1;
        drunk=level>0x7fffffff ? 0 : level>50000 ? 50000 : level;
        return;
    }
    if (code>=171 && code<=178 && code!=173 && code!=174) {
        actorRpc(code,p,n);
        return;
    }
    if (code==57 || code==96) { // RemoveVehicleComponent / SCMEvent
        if (code==57) {
            if (n>=4) if (auto* v=incomingCar(integer(p,2))) componentEvent(*v,integer(p+2,2),false);
        } else if (n>=18) {
            auto* v=incomingCar(integer(p+6,4));
            if (!v) return;
            const unsigned event=integer(p+2,4),a=integer(p+10,4),b=integer(p+14,4);
            if (event==1 && (a<=3 || a==0xffffffffu)) {
                v->paintjob=a<3 ? int(a) : -1;
                v->tuningDirty=true;
            } else if (event==2) componentEvent(*v,a,true);
            else if (event==3) {
                if (a<256) v->primary=a;
                if (b<256) v->secondary=b;
            } else if (event==4 && a<=1 && b<=255) {
                if (auto* peer=findRemote(integer(p,2))) {
                    const unsigned driver=integer(p,2);
                    if (a && (peer->car!=v->id || peer->seat)) return;
                    peer->inModShop=a!=0;
                    peer->shopInterior=a ? b : 0;
                    if (!a && passengerShop.car==v->id && passengerShop.driver==driver)
                        leavePassengerShop();
                    if (a && seat && riding==v->id && !passengerShop.car) {
                        passengerShop={riding,driver,world.interior,v->interior,uint8_t(b)};
                        v->interior=uint8_t(b);
                        changeInterior(uint8_t(b));
                    }
                }
            }
        }
        return;
    }
    const auto priorGeneration=scene.generation;
    // Reliable ordered RPCs retain their original arrival tick while
    // dispatch drains the backlog. Use it for both ends of the move so
    // a missing unrelated packet does not extend the object's travel.
    uint32_t motionTime=now;
    if (drainingOrdered && (code==45 || code==46 || code==75 || code==99 || code==122))
        motionTime=orderedArrival;
    if (scene.rpc(code,p,n,motionTime,config.dl ? &downloads : nullptr,&editor)) {
        if ((code==47 && n==2) || (code==44 && priorGeneration!=scene.generation)) {
            unsigned object=integer(p,2);
            retireTarget(0,object);
            // CObjectPool::Create deletes an existing ID first. Only
            // invalidate bindings after a replacement passed validation.
            if (preview.object==int(object)) {
                preview.object=-1;
                preview.camera=preview.look=false;
                preview.lookTrack={};
            }
            if (streamSupport==object) streamSupport=0;
            if (object) {
                auto detach=[&](Remote& peer) {
                    if (peer.surf.object==object) peer.surf={};
                };
                for (auto& peer:peers) detach(peer);
                for (unsigned i=0;i<waitingPeers.count;i++)
                    detach(waitingPeers.entries[waitingPeers.order[i]]);
            }
        }
        return;
    }
    if (code==87 && n==2 && serial>=0) {
        // Do not let an older FootSync restart a task after ClearAnimations.
        // Equally, a delayed clear must not erase a newer streamed pose.
        if (auto* r=incomingPeer(integer(p,2)); r && r->synced) {
            if (uint16_t(serial-r->serial-1)>=32767) return;
            r->serial=serial;
        }
    }
    if (interfaceRpc(code,p,n)) return;
    if (code==148 && n>=4) { hitch(integer(p+2,2),integer(p,2)); return; }
    if (code==149 && n>=2) { hitch(integer(p,2),0); return; }
    if (code==71) {
        // CPed::ExitVehicle issues TASK_LEAVE_CAR except on passenger trains.
        auto* v=vehicle(riding);
        if (!v || v->model==538 || v->model==570) return;
        leavePassengerShop();
        trigger=sight=false;
        exitRequested=true;
        return;
    }
    if (code==26 || code==154) {
        if (n<(code==26 ? 5u : 4u)) return;
        auto* r=incomingPeer(integer(p,2));
        const unsigned number=integer(p+2,2);
        auto* v=incomingCar(number);
        if (!v || !r || r->health<=0) return;
        // Foot packets continue during the approach. Order the two door
        // events independently, even after the animation has ended.
        if (serial>=0) {
            if (r->doorSerial>=0 && now-r->doorTime<=6000 &&
                uint16_t(serial-r->doorSerial-1)>=32767) return;
            r->doorSerial=serial;
            r->doorTime=now;
        }
        // A reliable door event can overtake an older unreliable seat update.
        // Keep newer foot positions, but never resurrect a seat after RPC 154.
        const bool newer=serial>=0 && (!r->synced || uint16_t(serial-r->serial-1)<32767);
        if (code==26) {
            if (r->car || (p[4] && !v->passengers())) return;
            unsigned place=0;
            if (p[4]) {
                for (place=1;place<=v->passengers();place++) {
                    if (riding==number && seat==place) continue;
                    if (!findSeatClaim(peers,waitingPeers,[&](const Remote& other) {
                        return &other!=r && other.health>0 &&
                            ((other.car==number && other.seat==place) ||
                             other.door.reserves(number,place,now));
                    })) break;
                }
                if (place>v->passengers()) return;
            }
            r->door={number,place,now,false,!place && driven(number)};
        } else {
            // The first seat snapshot itself may be delayed or missing.
            if (newer && (!r->car || r->car==number)) {
                r->serial=serial;
                r->synced=true;
            }
            if (r->car==number && newer) {
                releaseDriver(v,*r,serial,now);
                r->door={number,r->seat,now,true};
                r->car=r->seat=0;
                r->speed=0;
                r->cuffed=r->attacking=r->aiming=false;
            } else if (!r->car && r->door.vehicle==number && !r->door.exiting) r->door={};
        }
        return;
    }
    if (code==161 && n==4) {
        if (auto* v=incomingCar(integer(p,2))) {
            // CVehiclePool::AssignSpecialParams only raises the marker.
            // The full RPC 24 replaces it, including explicit clears.
            if (p[2]) v->objective=true;
            v->locked=p[3]!=0;
            v->paramsDirty=true;
        }
        return;
    }
    if (code==24 || code==106 || code==98) {
        if (n<2) return;
        auto* v=incomingCar(integer(p,2));
        if (!v) return;
        if (code==24 && n>=18) {
            auto param=[&](int index)->int8_t { return p[index]<=1 ? int8_t(p[index]) : -1; };
            v->engine=param(2);
            v->lights=param(3);
            v->alarm=param(4);
            v->locked=param(5);
            v->objective=param(8)==1;
            v->openWindows=0;
            for (int i=0;i<4;i++) if (param(14+i)==0) v->openWindows|=1u<<i;
            if (param(9)>=0) { v->siren=param(9)!=0; v->sirenDirty=true; }
            for (int i=0;i<6;i++) v->hinges[i]=param(i<2 ? 6+i : 8+i);
            v->paramsDirty=true;
        } else if (code==106 && n>=12) {
            v->damage={integer(p+2,4),integer(p+6,4),p[10],p[11]};
            // open.mp Vehicle::repair sends health first, then damage.
            v->repairPending=v->hp==1000 && v->damage==VehicleDamage{};
            v->damageDirty=true;
        } else if (code==98 && n>=3) {
            v->damage.tyres=p[2];
            v->damageDirty=true;
        }
        return;
    }
    if (n>=2 && (code==164 || code==165 || code==159 || code==160 || code==147 || code==70)) {
        unsigned number=integer(p,2);
        if (!number || number>=2000) return;
        Vehicle* v=incomingCar(number);
        if (code==164 && n>=28) {
            unsigned model=integer(p+2,4);
            Spawn pos{real(p+6),real(p+10),real(p+14),real(p+18)};
            float hp=real(p+24);
            if (model<400 || model>611 || !inWorld(pos.x,pos.y,pos.z) || !std::isfinite(pos.angle+hp)) return;
            if (lastDriven==number) lastDriven=0;
            if (damageVehicle==number) damageVehicle=0;
            if (v) retireTarget(1,number);
            if (v && v->locomotive()) {
                removeCoaches(number);
                v=incomingCar(number); // Removing a coach may promote a deferred engine.
            }
            if (!v) v=reserveVehicle(number);
            if (v) {
                *v={number,model,pos,fminf(65535,fmaxf(0,hp)),now,true,p[22],p[23]};
                // RPC 164 includes the initial interior before the damage
                // fields. RPC 65 can change it later without a stream-out.
                if (n>=29) v->interior=p[28];
                // Stream-in puts doors before panels, the opposite of RPC 106.
                if (n>=39) v->damage={integer(p+33,4),integer(p+29,4),p[37],p[38]};
                v->sirenCapable=n>=40 && p[39]!=0;
                if (n>=63) {
                    for (int i=40;i<54;i++) componentEvent(*v,999+p[i],true);
                    v->paintjob=p[54]>=1 && p[54]<=3 ? p[54]-1 : -1;
                    unsigned primary=integer(p+55,4),secondary=integer(p+59,4);
                    if (primary<256) v->primary=primary;
                    if (secondary<256) v->secondary=secondary;
                }
                v->tuningDirty=true;
                v->spawned=v->damageDirty=v->paramsDirty=true;
                // open.mp allocates these IDs but omits their stream-in RPCs.
                if (v->locomotive() && number<=1996) {
                    const float health=v->hp;
                    const auto interior=v->interior;
                    for (unsigned id=number+1;id<=number+3;id++) {
                        if (incomingCar(id)) continue;
                        if (auto* coach=reserveVehicle(id)) {
                            *coach={id,model==538 ? 570u : 569u,pos,health,now,true,p[22],p[23]};
                            coach->trainHead=number;
                            coach->interior=interior;
                            coach->spawned=true;
                        }
                    }
                }
            }
        } else if (v) {
            if (code==165) {
                removeVehicle(*v);
            } else if (code==70 && !wasted && !spectating && n>=3 && p[2]<=v->passengers()) {
                // CPed::PutIntoVehicle uses 036A / 0430 without an approach.
                if (!v->hp) return;
                if (!p[2] && findSeatClaim(peers,waitingPeers,[&](const Remote& other) {
                    return other.health>0 && other.car==number && !other.seat;
                })) return;
                if (!activateVehicle(number)) return;
                if (gear.selected==46) { gear.selected=0; gearChanged=true; }
                if (riding!=number || seat!=p[2]) {
                    resetPickupContacts();
                    clearSeat();
                }
                boarding=boardSeat=0;
                boardingDriver=-1;
                trigger=sight=manualSeat=exitRequested=false;
                aimSent=now-settings.aimMs;
                riding=number;
                serverPlacement=true;
                moved=findZ=false;
                action={};
                seat=p[2];
            } else if (code==159 || code==160) {
                // ScrSetVehiclePosition / ScrSetVehicleZAngle change the transform,
                // never the seat owner. TrailerSync authenticates against driverId.
                if (code==159) {
                    if (n!=14 || !inWorld(real(p+2),real(p+6),real(p+10))) return;
                    if (riding==number) resetPickupContacts();
                    v->pos.x=real(p+2); v->pos.y=real(p+6); v->pos.z=real(p+10);
                    for (auto& component:v->velocity) component=0;
                    v->correction=true;
                    v->loose=false;
                } else {
                    if (n!=6 || !std::isfinite(real(p+2))) return;
                    v->pos.angle=real(p+2);
                    v->headingDirty=true;
                }
                v->turnRate=v->acceleration=0;
                for (auto& w:v->angular) w=0;
                // Keep the motion watermark even when a teleport ends loose
                // extrapolation. An older packet must not undo this correction.
                if (serial>=0 && !v->staleMotion(uint16_t(serial),now))
                    v->stampMotion(uint16_t(serial),now);
            } else if (code==147 && n==6 && std::isfinite(real(p+2))) {
                v->hp=fminf(65535,fmaxf(0,real(p+2)));
                if (v->hp>0) v->deathReported=v->wrecked=false;
                if (v->hp!=1000) v->repairPending=false;
                v->hitBy=-1;
                v->healthDirty=true;
                v->correction=true;
            }
        }
        return;
    }
    if (code==124 && n>=4) {
        releasePending=false;
        if (integer(p,4)) {
            // ToggleSpectating resets the target even on a repeated enable.
            watch={};
            if (!spectating) {
                resetSync();
                clearSeat();
                trigger=sight=false; repeatWeapon=0;
                spectating=true;
                // An outstanding request no longer authorizes a normal spawn.
                if (phase==Phase::Spawning) phase=Phase::Selecting;
            }
        } else if (spectating) {
            // open.mp sets toSpawn when leaving spectate. Send Spawn (52)
            // directly, without another class or RequestSpawn exchange.
            if (forceClass) {
                resetSync();
                forceClass=spectating=wasted=false;
                preview={};
                watch={};
                request();
            } else {
                // Gun Game can send an explicit SpawnPlayer (129/2) in the
                // same receive batch. Let it consume the release first.
                releasePending=true;
            }
        }
        return;
    }
    if (spectating && (code==126 || code==127) && n>=3) {
        unsigned target=integer(p,2);
        if (p[2]<1 || p[2]>3 || (code==126 ? target>=1000 || target==id : !target || target>=2000)) return;
        if (staged && phase!=Phase::Joining) phase=Phase::Playing;
        preview.object=-1;
        streamTick=0;
        watch={code,target,p[2],watch.revision+1};
        preview.camera=preview.look=false;
        preview.positionTrack=preview.lookTrack={};
        return;
    }
    if (code==34 && n==8) { // SetPlayerSkillLevel
        unsigned who=integer(p,2), skill=integer(p+2,4), level=integer(p+6,2);
        if (who<1000 && skill<11 && level<=1000) skills[who].set(skill,level);
        return;
    }
    if (code==21 || (code==22 && n>=8) || (code==67 && n>=4) || (code==145 && n>=3)) {
        if (code==21) { gear.remove(-1); resetGear=true; }
        else if (code==22) {
            unsigned t=integer(p,4),ammo=integer(p+4,4);
            if (t>46 || !scm::Inventory::supported(t)) return;
            if (t==39 && !gear.has(40)) gear.give(40,1);
            gear.give(t,ammo>65535 ? 65535 : int(ammo));
            // CPed::GiveWeapon arms the new weapon, including melee slots.
        } else if (code==67) {
            unsigned t=integer(p,4);
            if (t<=46 && gear.has(t)) gear.selected=t;
        } else gear.setAmmo(p[0],integer(p+1,2));
        gearChanged=true;
        return;
    }
    if (code==155) {
        if (n%10) return;
        ++scoreRevision;
        for (unsigned at=0;at<n;at+=10) {
            unsigned who=integer(p+at,2);
            if (!nickname(who)[0]) continue;
            auto& s=scores[who];
            s.points=int32_t(integer(p+at+2,4));
            s.pingMs=integer(p+at+6,4);
            s.known=true;
        }
        return;
    }
    if (code==72 && n>=6) {
        unsigned who=integer(p,2);
        if (who<1000) {
            scores[who].rgb=integer(p+2,4)>>8;
            scores[who].alpha=p[2];
        }
        return;
    }
    if (code==11 && n>=4 && p[2] && p[2]<=24 && p[2]==n-4 && p[3+p[2]]==1) {
        unsigned who=integer(p,2);
        if (nickname(who)[0]) {
            for (unsigned i=0;i<p[2];++i)
                names[who][i]=p[3+i]>=32 && p[3+i]<127 ? char(p[3+i]) : '?';
            names[who][p[2]]=0;
            ++scoreRevision;
        }
        return;
    }
    if (code==137 && n>=8 && p[7]<=24 && p[7]<=n-8) {
        unsigned who=integer(p,2);
        if (who<1000) {
            scores[who]={};
            scores[who].joined=++scoreRevision;
            scores[who].rgb=integer(p+2,4)>>8;
            scores[who].alpha=p[2];
            scores[who].npc=p[6]!=0;
            for (unsigned i=0;i<p[7];i++)
                names[who][i]=p[8+i]>=32 && p[8+i]<127 ? char(p[8+i]) : '?';
            names[who][p[7]]=0;
        }
        return;
    }
    if (code==138 && n>=2 && integer(p,2)<1000) {
        const unsigned who=integer(p,2);
        scene.removeAccessories(who);
        names[who][0]=0;
        ++scoreRevision;
        scores[who]={};
        skills[who]={};
        auto release=[who](Vehicle& car) {
            if (!car.id) return;
            if (car.hitBy==int(who)) car.hitBy=65535;
            if (car.driverId==who) {
                car.driverId=65535;
                car.turnRate=car.acceleration=0;
            }
        };
        for (auto& car:cars) release(car);
        for (unsigned i=0;i<waitingCars.count;i++) release(waitingCars.entries[waitingCars.order[i]]);
        if (playerQuit) playerQuit(who);
        if (lastAttacker==int(who)) lastAttacker=-1;
    }
    if (code==93 && n>=8) {
        unsigned size=integer(p+4,4);
        // Optional GTG1 side script. Only accept frames on its reserved
        // server-message channel, never player chat or an arbitrary command.
        if (size<=n-8 && integer(p,4)==0x47545000) {
            if (size==17 && !memcmp(p+8,"GT projectiles v1",17)) {
                subscribe=true;
                return;
            }
            if (projectiles && size>=6 && size<120 && !memcmp(p+8,"@GTG1 ",6)) {
                char line[120];
                memcpy(line,p+8,size);
                line[size]=0;
                int a[9];
                char* cursor=line+6;
                for (int& field:a) {
                    char* next;
                    long value=strtol(cursor,&next,10);
                    if (next==cursor || value < -2000000 || value>2000000) return;
                    field=int(value);
                    cursor=next;
                }
                if (cursor!=line+size || a[0]<0 || a[0]>=1000 || a[1]<=0 ||
                    a[2]<0 || a[2]>150 || !inWorld(a[3]*.01f,a[4]*.01f,a[5]*.01f)) return;
                Projectile* slot=nullptr;
                for (auto& s:shots) {
                    if (s.serial==unsigned(a[1]) && s.owner==unsigned(a[0])) {
                        if (s.tick>=unsigned(a[2])) return;
                        slot=&s;
                        break;
                    }
                    if (!slot && (!s.serial || now-s.received>3000)) slot=&s;
                }
                if (!slot) return;
                Projectile sample{};
                sample.owner=a[0]; sample.serial=a[1]; sample.tick=a[2];
                sample.received=now; sample.dirty=true;
                for (int i=0;i<3;i++) {
                    if (abs(a[6+i])>4000) return;
                    sample.p[i]=a[3+i]*.01f;
                    sample.v[i]=a[6+i]*.01f;
                }
                *slot=sample;
                return;
            }
        }
        if (size<=n-8) chatLine(nullptr,p+8,size,integer(p,4)>>8);
        return;
    }
    if (code==101 && n>=3 && p[2]<=n-3) {
        unsigned who=integer(p,2);
        if (who>=1000) return;
        if (settings.localChat && who!=id && phase==Phase::Playing) {
            const auto* car=riding ? vehicle(riding) : nullptr;
            const auto* here=car ? &car->pos : footPoseValid && !riding ? &footPose : nullptr;
            if (const auto* sender=findRemote(who); sender && here) {
                const auto& there=sender->to;
                if (hypotf(hypotf(here->x-there.x,here->y-there.y),here->z-there.z)>settings.chatRadius)
                    return;
            }
        }
        char fallback[20];
        snprintf(fallback,sizeof fallback,"Player %u",who);
        chatLine(nickname(who)[0] ? nickname(who) : fallback,p+3,p[2],scores[who].rgb);
        return;
    }
    auto validStyle=[](unsigned v) { return (v>=4 && v<=7) || v==15 || v==16; };
    if (code==69 && n>=3) { // SetPlayerTeam
        unsigned who=integer(p,2);
        if (who==id) team=spawnTeam=p[2];
        else if (auto* r=incomingPeer(who)) r->team=p[2];
        return;
    }
    if (code==89) { // SetPlayerFightingStyle
        if (n<3 || !validStyle(p[2])) return;
        unsigned who=integer(p,2);
        if (who==id) fightingStyle=p[2];
        else if (who<1000) {
            if (auto* peer=incomingPeer(who)) peer->fightingStyle=p[2];
        }
        return;
    }
    if (code==32 && n>=23) {
        unsigned who=integer(p,2);
        Spawn data{real(p+7),real(p+11),real(p+15),real(p+19),integer(p+3,4)};
        if (!validSkin(data.skin,&downloads) || who==id || who>=1000 || !inWorld(data.x,data.y,data.z) || !std::isfinite(data.angle)) return;
        auto* r=incomingPeer(who);
        if (r) retireTarget(2,who);
        if (!r) for (auto& peer:peers) if (peer.id<0) {
            r=&peer;
            peerSlot[who]=uint8_t(r-peers+1);
            break;
        }
        if (!r) r=waitingPeers.append(who);
        if (!r) return;
        *r={};
        r->id=int(who);
        r->streamRevision=++actorRevision;
        r->team=p[2];
        if (n>=28 && validStyle(p[27])) r->fightingStyle=p[27];
        if (n>=27) {
            scores[who].rgb=integer(p+23,4)>>8;
            scores[who].alpha=p[23];
        }
        r->from=r->to=data;
        return;
    }
    if (code==138 && n>=2 && watch.rpc==126 && watch.target==integer(p,2)) watch={};
    if (code==163 && n>=2) scene.removeAccessories(integer(p,2));
    // SET_CHAR_MONEY (03FE) on a streamed player is distinct from the HUD
    // balance. Spawn its pickup only once on the death notification.
    if (code==166 && n && settings.deathDrop && settings.deathDrop<=0x7fffffff) {
        auto* r=findRemote(integer(p,n==1 ? 1 : 2));
        if (r && r->health>0) for (auto& d:cashDrops) if (!d.amount) {
            d={r->to.x,r->to.y,r->to.z,settings.deathDrop,now,unsigned(world.interior),downloads.world};
            break;
        }
    }
    auto markDead=[](Remote& r) {
        r.door={};
        r.health=r.armour=r.car=r.seat=0;
        r.action={};
        r.surf={};
        r.contact=r.attacking=r.aiming=r.hasAim=r.fired=r.cuffed=false;
        r.speed=0;
        for (auto& speed:r.travel) speed=0;
    };
    // The legacy one-byte death message also left a weapon on the ground.
    // Modern 0.3.7 deaths have a 16-bit player ID and server-owned pickups.
    if (code==166 && n==1) {
        if (auto* r=incomingPeer(*p); r && r->health>0) {
            markDead(*r);
            int model=scm::Inventory::model(r->weapon);
            if (model>0 && (r->weapon<16 || r->weapon>18)) {
                if (auto* slot=pickups.slot(65536+*p,true))
                    *slot={65536+*p,model,1,r->to.x,r->to.y,r->to.z,*p};
            }
        }
        return;
    }
    if ((code==163 || code==138 || code==166) && n>=2) {
        if (auto* r=incomingPeer(integer(p,2))) {
            if (code!=166) retireTarget(2,r->id);
            if (code==166) markDead(*r);
            else if (!waitingPeers.erase(r)) {
                peerSlot[r->id]=0;
                if (waitingPeers.take(*r)) {
                    peerSlot[r->id]=uint8_t(r-peers+1);
                    r->contact=false;
                    r->from=r->to;
                } else *r={};
            }
        }
        return;
    }
    if (code==153 && n==8 && validSkin(integer(p+4,4),&downloads)) {
        unsigned who=integer(p,4);
        if (id==who) spawn.skin=integer(p+4,4);
        else if (auto* r=incomingPeer(who)) r->to.skin=integer(p+4,4);
        return;
    }
    if (!wasted && code==66 && n==4 && std::isfinite(real(p))) {
        damageRemainder=0;
        armour=fminf(255,fmaxf(0,real(p)));
    }
    if (code == 130 && n) {
        return fail(p[0] == 2 ? "NAME REJECTED" : p[0] == 1 ? "VERSION REJECTED" : "JOIN REJECTED");
    }
    if (code == 139 && phase == Phase::Joining && n >= 15) {
        restarting=false;
        retries=0;
        settings={};
        settings.zones=p[0]&0x80;
        settings.interiorWeapons=p[0]&0x20;
        settings.localChat=p[0]&0x10;
        settings.noEntrances=p[8]&4;
        Bits init(p,n);
        init.pos=4;
        uint32_t radius=init.le(4);
        memcpy(&settings.chatRadius,&radius,4);
        if (!(settings.chatRadius>=0 && std::isfinite(settings.chatRadius))) settings.chatRadius=0;
        if (n>=50) {
            init.pos=201;
            settings.lan=init.bits(1);
            settings.deathDrop=init.le(4);
            settings.instagib=init.bits(1);
            auto rate=[&]() {
                unsigned ms=init.le(4);
                return ms>=10 && ms<=1000 ? ms : 50u;
            };
            settings.footMs=rate();
            settings.carMs=rate();
            settings.aimMs=rate();
            settings.multiplier=init.le(4);
            unsigned mode=init.le(4);
            if (mode<=2) settings.lagComp=mode;
        }
        usePlayerPedAnims=(p[0]&0x40)!=0; // InitGame, second bit (MSB first)
        manualEngineLights=(p[8]&1)!=0;
        world.stunts=(p[4]&8)!=0;
        if (n>=20) {
            Bits b(p,n);
            b.pos=37;
            uint32_t word=b.le(4);
            float distance;
            memcpy(&distance,&word,4);
            if (distance>=0 && std::isfinite(distance)) visibility.distance=distance;
            visibility.throughWalls=(p[8]&2)!=0;
            b.pos=120;
            visibility.tags=b.bits(1);
            visibility.mode=b.le(4);
            if (visibility.mode>2) visibility.mode=0;
        }
        if (n>=26) {
            Bits b(p,n);
            b.pos=169;
            uint32_t word=b.le(4);
            float value;
            memcpy(&value,&word,4);
            if (fabsf(value)<=1.f) world.gravity=value;
        }
        // InitGame: one show-name-tags bit followed by a 32-bit marker
        // mode. The following hour and weather bytes are unaligned.
        if (n>=22) {
            int hour=((p[19]<<1)&255)|(p[20]>>7);
            if (hour<24) {
                world.hour=hour;
                world.minute=0;
                world.timeChanged=true;
            }
            world.setWeather(((p[20]<<1)&255)|(p[21]>>7));
        }
        // InitGame packs the length-prefixed hostname at bit 395.
        if (n>=51) {
            Bits b(p,n);
            b.pos=395;
            unsigned len=b.le(1);
            if (b.size-b.pos>=len*8) {
                for (unsigned i=0;i<len;i++) {
                    unsigned ch=b.le(1);
                    if (i<sizeof serverName-1) serverName[i]=ch>=32 && ch!=127 ? char(ch) : ' ';
                }
                serverName[len<sizeof serverName ? len : sizeof serverName-1]=0;
                // The 212 model flags follow the hostname without byte alignment.
                if (b.size-b.pos>=212*8+32) {
                    for (auto& flag:settings.models) flag=b.le(1);
                    vehicleFriendlyFire=b.le(4)!=0;
                }
            }
        }
        classes = integer(p + 9, 4);
        id = integer(p + 13, 2);
        if (classes > 65535)
            return fail("INVALID CLASSES");
        request();
        return;
    }
    if ((code == 128 && phase == Phase::LoadingClass) || code == 68) {
        if (code == 128) {
            if (!n) return;
            if (!p[0]) {
                // OnPlayerRequestClass may reject selection during login.
                // Its unused payload must never replace SetSpawnInfo.
                phase=Phase::ClassDenied;
                return;
            }
            p++;
            n--;
        }
        if (n < 22)
            return fail("BAD SPAWN DATA");
        // SetSpawnInfo defines a future life. SetPlayerPos and SetPlayerSkin
        // only affect the current actor.
        Spawn next{real(p+6),real(p+10),real(p+14),real(p+18),integer(p+1,4)};
        if (!validSkin(next.skin,&downloads)) next.skin=0;
        if (!inWorld(next.x,next.y,next.z) || !std::isfinite(next.angle))
            return fail("BAD SPAWN POSITION");
        spawnInfo=next;
        spawnTeam=p[0];
        classGear={};
        if (n>=46) for (int i=2;i>=0;i--) {
            unsigned t=integer(p+22+4*i,4), ammo=integer(p+34+4*i,4);
            if (t<=46 && ammo<=65535) classGear.give(t,ammo);
        }
        if (code==128) {
            spawn=spawnInfo;
            phase=Phase::Selecting;
        }
        return;
    }
    if (code==129 && n>=4) {
        const unsigned decision=integer(p,4);
        if (decision>2 || (decision!=2 && phase!=Phase::Spawning)) return;
        if (!decision) {
            phase = Phase::Selecting;
            return;
        }
        spawnPlayer();
        return;
    }
    if (wasted && (code==12 || code==13 || code==19 || code==14)) return;
    if ((code == 12 || code == 13) && n >= 12) {
        float x = real(p), y = real(p + 4), z = real(p + 8);
        if (!inWorld(x,y,z))
            return fail("OUTSIDE WORLD");
        resetPickupContacts();
        spawn.x = x;
        spawn.y = y;
        spawn.z = z;
        streamTick=0;
        findZ=code==13;
        findStarted=now;
        clearSeat();
        moved = true;
        if (n == 16) {
            p += 12;
            code = 19;
            n = 4;
        }
    }
    if (code == 19 && n >= 4 && std::isfinite(real(p))) {
        spawn.angle = fmodf(real(p), 360);
        turned = true;
    }
    if (code == 14 && n == 4 && std::isfinite(real(p))) {
        damageRemainder=0;
        health = fminf(255, fmaxf(0, real(p)));
        // A game mode can apply fatal bonus damage in OnPlayerTakeDamage.
        if (!health && !spectating && phase == Phase::Playing) {
            if (lastAttacker>=0 && now-hitTime<1200) die(lastAttacker,lastWeapon);
            else die(65535,255);
        } else if (health>0) lastAttacker=-1;
    }
}
void Session::unsupported(bool rpc,unsigned code,unsigned bytes) {
    auto& count=rpc ? unknownRpcs : unknownPackets;
    ++count;
    auto& flags=seenUnknown[rpc][code>>3];
    unsigned mask=1u<<(code&7);
    if (flags&mask) return;
    flags|=mask;
    fprintf(stderr,"SA:MP unhandled %s %u (%u bytes)\n",rpc ? "RPC" : "packet",code,bytes);
}
void Session::handle(const uint8_t *p, unsigned n,int serial) {
    if (!n)
        return;
    switch (p[0]) {
    case 208: {
        if (n<5 || visibility.mode!=1) return;
        unsigned count=integer(p+1,4);
        if (count>1000) return;
        // CNetGame::Packet_MarkersSync updates only the listed players.
        // Validate the unaligned packet before applying any changes.
        for (int pass=0;pass<2;pass++) {
            Bits b(p+5,n-5);
            for (unsigned i=0;i<count;i++) {
                unsigned who=b.le(2);
                bool visible=b.bits(1);
                if (who>=1000 || !b.ok) return;
                int16_t x=0,y=0,z=0;
                if (visible) { x=b.le(2); y=b.le(2); z=b.le(2); }
                if (!b.ok) return;
                if (pass && who!=id && names[who][0]) {
                    auto& s=scores[who];
                    s.x=x; s.y=y; s.z=z;
                    s.marked=visible;
                    s.markerKnown=true;
                }
            }
        }
        visibility.snapshot=true;
        return;
    }
    case 29:
        return fail("CONNECTION ATTEMPT FAILED",true);
    case 31:
        return fail("SERVER FULL");
    case 32:
        return fail("DISCONNECTED");
    case 33:
        return fail("CONNECTION LOST",true);
    case 23: // RakNet keepalive, already acknowledged by datagram()
    case 41: // Received static data, unused by the game
    case 9: // RakNet connected pong
        return;
    case 36:
        return fail("BANNED");
    case 37:
        return fail("PASSWORD REQUIRED OR WRONG");
    case 6:
        if (n >= 5) {
            uint8_t pong[9] = {9};
            memcpy(pong + 1, p + 1, 4);
            memcpy(pong + 5, &now, 4);
            message(pong, 72, false);
        }
        return;
#ifdef MP_LEGACY
    case 12:
        if (phase != Phase::Connecting || n < 3 || p[1] != n - 2 || p[n - 1])
            return;
        for (const auto &entry : replies)
            if (!strcmp(entry.challenge, (const char *)p + 2)) {
                uint8_t response[42] = {12, 40};
                memcpy(response + 2, entry.reply, 40);
                phase = Phase::Authenticating;
                message(response, 336);
                return;
            }
        return fail("UNSUPPORTED SERVER AUTH");
    case 34: {
        if (phase != Phase::Authenticating || n != 13)
            return;
        uint8_t incoming[7] = {30};
        const char *s = config.ip;
        for (int i = 1; i <= 4; i++) {
            incoming[i] = atoi(s);
            if (i < 4)
                s = strchr(s, '.') + 1;
        }
        incoming[5] = port;
        incoming[6] = port >> 8;
        phase = Phase::Joining;
        message(incoming, 56);
        if (!live())
            return;
        uint8_t join[128]{};
        Bits b(join, sizeof join);
        const unsigned version=config.dl ? 4062 : Version;
        b.le(4, version);
        b.le(1, 1);
        b.string(config.nick);
        b.le(4, integer(p + 9, 4) ^ version);
        unsigned identity = 2166136261u;
        for (const char *c = config.nick; *c; c++)
            identity = (identity ^ *c) * 16777619u;
        char key[24];
        snprintf(key, sizeof key, "%llX", 1001ULL * identity);
        b.string(key);
        b.string("SanOpendreas");
        rpc(25, join, b.bytes());
        return;
    }
#endif
    case 20: {
        if (phase < Phase::Joining || n < 3)
            return;
        Bits b(p + 2, n - 2);
        unsigned count = b.compact(4);
        if ((p[1]==47 || p[1]==122) && count!=16) return;
        if (!b.ok || count > b.size - b.pos)
            return;
        auto& payload=rpcPayload;
        unsigned bytes=count/8;
        if (bytes+(count%8!=0)>((p[1]==155 || p[1]==61) ? sizeof payload : 4096u)) return;
        for (unsigned i = 0; i < bytes; i++)
            payload[i] = b.le(1);
        if (count%8) payload[bytes++]=uint8_t(b.bits(count%8)<<(8-count%8));
        // Generated from the receive inventory by tools/multiplayer/check_samp.py.
        static constexpr uint8_t handled[32]={
            0x00,0xf8,0x7f,0x7d,0xff,0xff,0x85,0xbf,
            0xff,0xff,0xff,0xff,0xef,0x9f,0x33,0xff,
            0xe7,0x0e,0xff,0xff,0xff,0xfe,0x9d,0x02,
            0x00,0x00,0x00,0x00,0x00,0x00,0x00,0x00
        };
        if (!(handled[p[1]>>3]&(1u<<(p[1]&7)))) unsupported(true,p[1],bytes);
        onRpc(p[1],payload,bytes,serial);
        return;
    }
    default:
        unsupported(false,p[0],n);
    }
}
// SAMPRakNet::ReplyToOmpClientAccessRequest and SocketLayer::SendTo.
// Only server-to-client packets change. Client sends keep the regular
// RakNet framing, version string and third-party client identity.
void Session::receiveWire(uint8_t* data,unsigned size) {
    if (!config.ompEncryption) {
        datagram(data,size);
        return;
    }
    if (!omp.negotiated) {
        if (phase!=Phase::Opening) return;
        if (size==13 && data[0]==94 && integer(data+1,4)==0x006f6d70) {
            if (!omp.requested) return;
            if (integer(data+9,4)!=0x000104) return fail("UNSUPPORTED OMP ENCRYPTION VERSION");
            omp.key=integer(data+5,4);
            omp.negotiated=true;
            ++traffic.received;
            traffic.bytesIn+=size;
            if (!omp.pending) return;
            // UDP can deliver the encrypted open reply before the key.
            omp.pending=false;
            data=omp.reply;
            size=sizeof omp.reply;
        } else if (size==3 && data[0]!=26 && omp.requested) {
            memcpy(omp.reply,data,size);
            omp.pending=true;
            return;
        } else {
            if (size<=2 || (size==3 && data[0]==26)) datagram(data,size);
            return;
        }
    }
    if (size<2 || size>1501) return;
    uint8_t checksum=0;
    for (unsigned i=1;i<size;++i) {
        data[i]^=uint8_t(omp.key>>(8*((i-1)%4)));
        checksum^=data[i]&0xaa;
    }
    if (checksum!=data[0]) return;
    if (!omp.active) {
        if (size!=3 || data[2]!=0 || (data[1]!=25 && data[1]!=31)) return;
        omp.active=true;
    }
    ++traffic.bytesIn;
    datagram(data+1,size-1);
}

void Session::datagram(const uint8_t *p, unsigned n) {
    if (!live() || phase==Phase::Retry || !n || n > 1500)
        return;
    ++traffic.received;
    traffic.bytesIn+=n;
    if (phase == Phase::Opening) {
        if (p[0] == 26 && n == 3) {
            omp.requested=config.ompEncryption;
            cookie = integer(p + 1, 2) ^ (omp.requested ? 0x6d70 : 0x6969);
            openRequest();
        } else if (p[0] == 25 && n <= 2) {
            if (config.ompEncryption && !omp.active) return fail("OMP ENCRYPTION UNAVAILABLE");
            phase = Phase::Connecting;
            // RakClient::SetPassword includes the terminator for nonempty passwords.
            uint8_t req[1+sizeof joinPassword]={11};
            unsigned size=*joinPassword ? strlen(joinPassword)+1 : 0;
            memcpy(req+1,joinPassword,size);
            memset(joinPassword,0,sizeof joinPassword);
            message(req,8*(1+size));
        } else if (n <= 2)
            handle(p, n);
        return;
    }
    Bits b(p, n);
    if (b.bits(1)) {
        unsigned ranges = b.compact(2);
        if (ranges > 256)
            return;
        while (ranges--) {
            bool single = b.bits(1);
            unsigned lo = b.le(2), hi = single ? lo : b.le(2);
            if (!b.ok)
                return;
            acknowledge(lo,hi);
        }
        last = now;
    }
    while (live() && b.ok && b.pos + 28 <= b.size) {
        unsigned num = b.le(2), rel = b.bits(4);
        if (rel < 6 || rel > 10)
            return;
        Delivery packet{uint16_t(num),0,uint8_t(rel),0};
        if (rel == 7 || rel >= 9) {
            packet.channel=uint8_t(b.bits(5));
            packet.index=uint16_t(b.le(2));
        }
        bool split = b.bits(1);
        unsigned group=0,part=0,parts=0;
        if (split) {
            group=b.le(2);
            part=b.compact(4);
            parts=b.compact(4);
        }
        unsigned count = b.compact(2), offset = b.bytes(), bytes = (count + 7) / 8;
        if (!b.ok || !count || offset + bytes > n)
            return;
        last = now;
        b.pos = (offset + bytes) * 8;
        const unsigned slot=num%ReceiveHistory;
        const bool duplicate=rel>=8 && received[slot] && seen[slot]==num;
        ReceiveWindow::Message ready;
        const auto result=duplicate ? ReceiveWindow::Stored :
            inbox.accept(packet,ordered[packet.channel],now,split,group,part,parts,p+offset,bytes,ready);
        if (result==ReceiveWindow::Retry) continue;
        if (rel>=8) {
            if (config.dl && artworkAckDebt<200) artworkAckDebt+=2;
            uint8_t ack[4]{};
            Bits a(ack, sizeof ack);
            a.bits(1, 1);
            a.compact(2, 1);
            a.bits(1, 1);
            a.le(2, num);
            if (!wire(ack, a.bytes()))
                return fail("ACK FAILED",true);
            received[slot]=true;
            seen[slot]=num;
        }
        if (result==ReceiveWindow::Ready)
            deliver(ready.packet,ready.data ? ready.data : p+offset,ready.size);
    }
}
void Session::dispatch(uint16_t serial,const uint8_t* p,unsigned n) {
    if (*p==207) footSync(p,n,serial);
    else if (*p==209 || *p==210) motionSync(p,n,serial);
    else if (*p==200 || *p==211) carSync(p,n,serial);
    else if (*p==206) bullet(p,n,serial);
    else if (*p==203 && phase==Phase::Playing) {
        if (n==34) if (auto* r=incomingPeer(integer(p+1,2))) {
            if (r->aimSeen && uint16_t(serial-r->aimSerial-1)>=32767) return;
            // Delayed pre-shot aim must not restore a stale reload or yaw.
            if (r->shotSeen && now-r->shotTime<500 && uint16_t(serial-r->lastBullet-1)>=32767) return;
            float x=real(p+4),y=real(p+8),z=real(p+12),horizontal=hypotf(x,y);
            if (fabsf(horizontal*horizontal+z*z-1)<.05f && std::isfinite(real(p+28)) &&
                inWorld(real(p+16),real(p+20),real(p+24))) {
                if (horizontal>.00001f) r->aimHeading=atan2f(-x,y);
                else if (!r->hasAim) r->aimHeading=r->to.angle*.01745329252f;
                r->pitch=atan2f(-z,horizontal);
                if ((p[32]>>6)==3 && (r->weaponState!=3 || now-r->aimTime>=500)) r->reloadStart=now;
                r->cameraMode=p[3];
                r->aimZ=real(p+28);
                r->zoom=p[32]&63;
                r->aspect=p[33];
                r->weaponState=p[32]>>6;
                if (r->weaponState==3) r->shotCancelled=true;
                r->aimSerial=serial;
                r->aimSeen=r->hasAim=true;
                r->aimTime=now;
                for (int i=0;i<3;i++) r->aimOrigin[i]=real(p+16+4*i);
                if (r->contact && (r->contactWeapon==16 || r->contactWeapon>=35) && now-r->strikeTime<=100) {
                    r->releasePitch=r->pitch;
                    r->releaseAngle=r->aimHeading;
                }
            }
        }
    } else handle(p,n,serial);
}
void Session::deliver(Delivery packet,const uint8_t* p,unsigned n) {
    const unsigned channel=packet.channel;
    if (packet.reliability==7 || packet.reliability==10) {
        auto& next=sequenced[channel];
        if (uint16_t(packet.index-next)>=0x8000) {
            // Movement can overtake aim and fire on the same channel.
            // Their per-player serial checks keep the newest pose.
            if (n && (*p==203 || *p==206) && uint16_t(next-packet.index)<=16)
                dispatch(packet.serial,p,n);
            return;
        }
        next=uint16_t(packet.index+1);
    }
    if (packet.reliability!=9) return dispatch(packet.serial,p,n);
    // The inbox has already committed all messages beyond the gap.
    auto& next=ordered[channel];
    ++next;
    dispatch(packet.serial,p,n);
    while (live()) {
        ReceiveWindow::Message ready;
        if (!inbox.pop(channel,next,now,ready)) break;
        ++next;
        orderedArrival=ready.since;
        drainingOrdered=true;
        dispatch(ready.packet.serial,ready.data,ready.size);
        drainingOrdered=false;
    }
}
// Ordinary on-foot firearms. Weapon damage uses the shared point accumulator.
static float shotDamage(unsigned weapon) {
    switch (weapon) {
    case 22: case 28: case 32: return 8.25f;
    case 23: return 13.2f;
    case 24: return 46.2f;
    case 25: case 26: return 49.5f;
    case 27: return 39.6f;
    case 29: return 8.25f;
    case 30: case 31: return 9.9f;
    case 33: return 24.75f;
    case 34: return 41.25f;
    case 38: return 46.2f;
    default: return 0;
    }
}

void Session::aim(bool aiming,bool firing,const float* eye,float yaw,float pitch,int clip,bool reload) {
    if (wasted || spectating || phase!=Phase::Playing) return;
    if (riding || gear.selected!=repeatWeapon || now-releaseTime>=(repeatWeapon==16 ? 150u : 250u)) repeatWeapon=0;
    const bool start=aiming && !sight;
    sight=aiming;
    // In mode zero the muzzle ray was already published at fire time.
    if (!settings.lagComp && firing && trigger && now-aimSent<settings.aimMs &&
        shotDamage(riding ? gear.at(4) : gear.selected)) return;
    trigger|=firing;
    // InitGame translates wire lag modes 1/2/0 into internal modes 0/1/2.
    // CLocalPlayer::Process uses the negotiated aim rate for wire mode 0.
    const bool active=aiming || firing || reload || repeatWeapon;
    const bool reloadChanged=reload!=((lastAim[30]>>6)==3);
    if (!active && riding && seat && !reloadChanged) return;
    const unsigned interval=!active ? 1000u :
        (riding || repeatWeapon || !settings.lagComp ? settings.aimMs : 100u);
    if (!firing && !start && !reloadChanged && now-aimSent<interval) return;
    if (!firing && repeatWeapon && repeatWeapon!=16) {
        aimSent=now;
        message(releaseAim,sizeof releaseAim*8,false);
        return;
    }
    uint8_t data[32]={203,uint8_t(!active ? (riding ? 18 : 4) : !riding && gear.selected==34 ? 7 : 53)};
    float dir[]={sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),-sinf(pitch)};
    memcpy(data+2,dir,12);
    memcpy(data+14,eye,12);
    memcpy(data+26,dir+2,4);
    data[30]=uint8_t((reload ? 3 : clip>=2 ? 2 : clip>0 ? 1 : 0)<<6);
    if (!firing && !start && now-aimSent<=500 && !memcmp(data,lastAim,sizeof data)) return;
    memcpy(lastAim,data,sizeof data);
    aimSent=now;
    // A single lost FootSync must not erase the entire rocket. Repeat
    // the fire bit with the same aim, never the next camera direction.
    if (firing && !riding && (gear.selected==35 || gear.selected==36 || gear.selected==39 || gear.selected==40)) {
        repeatWeapon=gear.selected;
        releaseTime=now;
        memcpy(releaseAim,data,sizeof data);
    }
    message(data,sizeof data*8,false);
}
void Session::damage(bool taking,unsigned who,float amount,int weapon,int part,bool actor) {
    uint32_t raw;
    memcpy(&raw,&amount,4);
    // RPCs 115 and 177 have a single direction bit before the unaligned values.
    uint8_t data[20]{};
    Bits b(data,sizeof data);
    b.le(1,20); b.le(1,actor ? 177 : 115); b.compact(4,113);
    b.bits(1,taking); b.le(2,who); b.le(4,raw); b.le(4,weapon); b.le(4,part);
    message(data,b.pos);
}
Vehicle* Session::vehicle(unsigned number) {
    if (!number || number>=2000) return nullptr;
    unsigned slot=carSlot[number];
    return slot && slot<=MaxCars && cars[slot-1].id==number ? &cars[slot-1] : nullptr;
}
// Hold the last prediction during a gap instead of drifting indefinitely
// or reversing to the last packet when extrapolation expires.
void Vehicle::driverSnapshot(unsigned driver,const Spawn& next,const float* speed,uint32_t now) {
    const unsigned gap=now-updated;
    const float yaw=remainderf(next.angle-pos.angle,360.f);
    const float dx=next.x-pos.x,dy=next.y-pos.y;
    acceleration=turnRate=0;
    for (auto& w:angular) w=0;
    // Driver sync has no angular velocity. Infer it only for consecutive
    // moving samples of the same car, avoiding corrections and spins.
    if (driver==driverId && !loose && !correction && !headingDirty && gap>=15 && gap<=200 &&
        fabsf(yaw)<=gap*.25f &&
        dx*dx+dy*dy<=64 && fabsf(next.z-pos.z)<=4) {
        const float current=hypotf(speed[0],speed[1]);
        const float previous=hypotf(velocity[0],velocity[1]);
        // The receive gap includes jitter. For a car rolling along the
        // measured chord, estimate elapsed time from mean velocity.
        float elapsed=gap;
        const float vx=speed[0]+velocity[0],vy=speed[1]+velocity[1];
        const float dot=dx*vx+dy*vy,v2=vx*vx+vy*vy;
        if (current>5 && previous>5 && dot>0 && dot*dot>.98f*v2*(dx*dx+dy*dy) &&
            speed[0]*velocity[0]+speed[1]*velocity[1]>.95f*current*previous) {
            const float ms=2000*dot/v2;
            if (ms>=30 && ms<=200 && fabsf(ms-gap)<=80 && fabsf(yaw)<=ms*.25f)
                elapsed=ms;
        }
        const float change=(current-previous)*1000.f/elapsed;
        // Reject impacts and reversals. Short gaps amplify arrival jitter.
        const bool aligned=speed[0]*velocity[0]+speed[1]*velocity[1]>.85f*current*previous;
        if (elapsed>=30 && current>.1f && change>=-16 && change<=10 && aligned)
            acceleration=change;
        // A reversal or a sudden speed change is an impulse, not a
        // continuing turn. Use the new velocity without inferred spin.
        if (current>1 && aligned && fabsf(change)<=45.f) {
            turnRate=yaw*1000.f/elapsed;
            angular[0]=(next.pitch-pos.pitch)*1000.f/elapsed;
            angular[1]=remainderf(next.roll-pos.roll,6.2831853f)*1000.f/elapsed;
            if (fabsf(angular[0])>5 || fabsf(angular[1])>5) angular[0]=angular[1]=0;
            angular[2]=turnRate*.01745329252f;
            HitFrame::worldRates(next,angular);
        }
    }
    driverId=driver;
    loose=false;
    pos=next;
    updated=now;
    memcpy(velocity,speed,sizeof velocity);
}
float Vehicle::renderBlend(float gap,float vertical,float speed,float dt,bool moving,bool fresh) const {
    // A fast car can travel over eight metres during a short outage.
    // Scale the snap threshold with velocity, but always honour corrections.
    const float range=8.f+(moving ? fminf(16.f,speed*.3f) : 0.f);
    if (fresh || correction || gap>range || fabsf(vertical)>8.f) return 1.f;
    const float expected=speed*(dt+1.f/24.f);
    const float excess=moving ? fmaxf(0,gap-expected-1.f) : 0.f;
    const float rate=24.f/(1.f+fminf(1.f,excess*.5f));
    return 1.f-expf(-rate*dt);
}
Spawn Vehicle::predicted(uint32_t time,float* motion) const {
    Spawn out=pos;
    const unsigned age=time-updated;
    if (motion) motion[0]=motion[1]=motion[2]=0;
    if (correction || age>0x7fffffff) return out;
    const float dt=fminf(age*.001f,.15f);
    const bool driven=!loose && driverId!=65535;
    const float speed=hypotf(velocity[0],velocity[1]);
    const float accel=driven && speed>.1f ? acceleration : 0;
    const float travel=accel<0 ? fminf(dt,-speed/accel) : dt;
    if (loose || driven) HitFrame(pos).advance(out,angular,travel);
    // Integrate rotating velocity at start, midpoint and end (Simpson).
    // Braking stops horizontal travel without reversing or freezing a fall.
    const float angle=driven ? turnRate*.01745329252f*travel*.5f : 0;
    const float c=cosf(angle),s=sinf(angle);
    const float end=accel ? fmaxf(0,1+accel*travel/speed) : 1;
    const float mx=c*velocity[0]-s*velocity[1],my=s*velocity[0]+c*velocity[1];
    const float vx=end*(c*mx-s*my),vy=end*(s*mx+c*my);
    const float dx=(velocity[0]+2*(1+end)*mx+vx)*travel/6;
    const float dy=(velocity[1]+2*(1+end)*my+vy)*travel/6;
    const float dz=velocity[2]*dt;
    const float distance2=dx*dx+dy*dy+dz*dz;
    const float scale=distance2>36 ? 6/sqrtf(distance2) : 1;
    out.x+=dx*scale;
    out.y+=dy*scale;
    out.z+=dz*scale;
    if (motion && age<=150 && distance2<=36) {
        motion[0]=vx;
        motion[1]=vy;
        motion[2]=velocity[2];
    }
    return out;
}
// Stock passenger counts. Seat 0 is always the driver.
unsigned Vehicle::capacity(unsigned model) {
    if (model<400 || model>611) return 0;
    switch (model) {
    case 431: case 437: return 8;
    case 449: case 537: case 538: case 569: case 570: case 590: return 5;
    case 483: return 2;
    case 400: case 404: case 405: case 409: case 413: case 416: case 418: case 420:
    case 421: case 426: case 427: case 428: case 438: case 440: case 445: case 458:
    case 459: case 466: case 467: case 470: case 479: case 482: case 487: case 490:
    case 492: case 497: case 498: case 507: case 516: case 529: case 540: case 546:
    case 547: case 550: case 551: case 560: case 561: case 566: case 567: case 579:
    case 580: case 582: case 585: case 596: case 597: case 598: case 604: case 609: return 3;
    case 406: case 425: case 430: case 432: case 435: case 441: case 446: case 448:
    case 450: case 452: case 453: case 454: case 472: case 473: case 476: case 481:
    case 484: case 485: case 486: case 493: case 509: case 510: case 512: case 513:
    case 519: case 520: case 530: case 531: case 532: case 539: case 553: case 564:
    case 568: case 571: case 572: case 574: case 583: case 584: case 591: case 595:
    case 606: case 607: case 608: case 610: case 611: return 0;
    default: return 1;
    }
}
bool Session::teammate(unsigned player) const {
    if (player==id || player>=1000 || team==255) return false;
    const unsigned slot=peerSlot[player];
    return slot && slot<=MaxRemote && peers[slot-1].id==int(player) && peers[slot-1].team==team;
}
bool Session::protectedVehicle(unsigned number,unsigned attacker) const {
    if (!number || vehicleFriendlyFire || team==255) return false;
    if (attacker!=id) return riding==number && !seat && teammate(attacker);
    for (const auto& r:peers)
        if (r.id>=0 && r.team==team && r.car==number && !r.seat && r.health>0) return true;
    return false;
}
Vehicle* Session::reserveVehicle(unsigned number) {
    for (auto& candidate:cars) if (!candidate.id) {
        carSlot[number]=uint8_t(&candidate-cars+1);
        return &candidate;
    }
    return waitingCars.append(number);
}

void Session::removeCoaches(unsigned number) {
    for (unsigned id=number+1;id<=number+3 && id<2000;id++)
        if (auto* coach=incomingCar(id); coach && coach->trainHead==number) removeVehicle(*coach);
}

void Session::removeVehicle(Vehicle& item) {
    const bool engine=item.locomotive();
    auto* v=&item;
    const unsigned number=v->id;
    retireTarget(1,number);
    carSlot[number]=0;
    for (auto& cab:cars) if (cab.trailer==number) cab.trailer=0;
    for (unsigned i=0;i<waitingCars.count;i++) {
        auto& cab=waitingCars.entries[waitingCars.order[i]];
        if (cab.trailer==number) cab.trailer=0;
    }
    if (riding==number) clearSeat();
    if (boarding==number) boarding=boardSeat=0;
    auto detach=[&](Remote& r) {
        if (r.car==number) r.car=r.seat=0;
        if (r.surf.vehicle==number) r.surf={};
        if (r.door.vehicle==number) r.door={};
    };
    for (auto& r:peers) detach(r);
    for (unsigned i=0;i<waitingPeers.count;i++) detach(waitingPeers.entries[waitingPeers.order[i]]);
    if (!waitingCars.erase(v)) {
        if (waitingCars.take(*v)) carSlot[v->id]=uint8_t(v-cars+1);
        else *v={};
    }
    if (lastDriven==number) lastDriven=0;
    if (damageVehicle==number) damageVehicle=0;
    if (engine) removeCoaches(number);
}

// CVehiclePool::Process drops a zero-health vehicle after 15 seconds.
// Do this after receiving corrections, including for deferred vehicles.
void Session::expireWrecks() {
    auto expired=[this](Vehicle& v) {
        if (!v.id || v.hp>0) {
            v.wrecked=false;
            return false;
        }
        if (!v.wrecked) {
            v.wreckSince=now;
            v.wrecked=true;
        }
        return now-v.wreckSince>15000;
    };
    for (unsigned i=waitingCars.count;i>0;--i) {
        if (i>waitingCars.count) continue;
        auto& v=waitingCars.entries[waitingCars.order[i-1]];
        if (expired(v)) removeVehicle(v);
    }
    for (auto& v:cars) if (expired(v)) removeVehicle(v);
}

// CVehiclePool::SendDestroyNotification. Observers still see the blast.
void Session::reportVehicleDeath(unsigned number,bool sunk) {
    auto* v=vehicle(number);
    if (phase!=Phase::Playing || !v || v->deathReported || spectating || (v->hp>0 && !sunk)) return;
    if (riding==number ? seat!=0 : lastDriven!=number || driven(number)) return;
    const uint8_t data[]={uint8_t(number),uint8_t(number>>8)};
    v->deathReported=true;
    lastDriven=0;
    rpc(136,data,sizeof data);
}
bool Session::driven(unsigned number) const {
    if (!number) return false;
    if (riding==number && !seat) return true;
    return findSeatClaim(peers,waitingPeers,[number](const Remote& r) {
        return r.car==number && !r.seat && r.health>0;
    })!=nullptr;
}
// A tractor can leave the render pool while its trailer remains visible.
template<class Pool>
static bool hasTractor(const Vehicle* cars,unsigned count,const Pool& waiting,unsigned number) {
    for (unsigned i=0;i<count;i++) if (cars[i].trailer==number) return true;
    for (unsigned i=0;i<waiting.count;i++)
        if (waiting.entries[waiting.order[i]].trailer==number) return true;
    return false;
}
bool Session::hitch(unsigned cab,unsigned trailer) {
    auto* v=incomingCar(cab);
    if (!v || trailer==cab || trailer>=2000) return false;
    if (v->trailer==trailer) return true;
    if (trailer) {
        auto* tow=incomingCar(trailer);
        if (tow && tow->trailer) return false;
        auto release=[&](Vehicle& other) {
            if (other.trailer==trailer || other.trailer==cab) other.trailer=0;
        };
        for (auto& other:cars) release(other);
        for (unsigned i=0;i<waitingCars.count;i++) release(waitingCars.entries[waitingCars.order[i]]);
        if (tow) tow->loose=false;
    }
    v->trailer=trailer;
    return true;
}
bool Session::seatBusy(unsigned number,unsigned place,int allowedDriver) const {
    return findSeatClaim(peers,waitingPeers,[&](const Remote& r) {
        if (r.health<=0) return false;
        if (r.car) return r.car==number && r.seat==place && (place || r.id!=allowedDriver);
        // Earlier approaches win. Break simultaneous requests by player ID.
        return r.door.reserves(number,place,now) &&
               (boarding!=number || boardSeat!=place || unsigned(r.id)<id);
    })!=nullptr;
}
bool Session::switchSeat() {
    auto* v=vehicle(riding);
    if (!v || phase!=Phase::Playing || !v->hp || wasted || spectating || exitRequested || action.special==24 ||
        passengerShop.car || !controllable) return false;
    unsigned count=v->passengers()+1;
    for (unsigned step=1;step<count;step++) {
        unsigned next=(seat+step)%count;
        if (seatBusy(riding,next)) continue;
        // A new 211 or 200 reports the change without an exit event.
        previousSeat=seat;
        damageVehicle=0;
        seatChanged=now;
        manualSeat=true;
        seat=next;
        trigger=sight=false;
        aimSent=now-settings.aimMs;
        sync=now-sendInterval(true);
        return true;
    }
    return false;
}
bool Session::canBoard(unsigned number,unsigned place,int driver) {
    auto* v=vehicle(number);
    if (wasted || spectating || !v || !visibleCar(*v) || phase!=Phase::Playing || riding || !v->hp || place>v->passengers()) return false;
    if (v->locked==1 || (driver>=0 && place)) return false;
    return !seatBusy(number,place,driver);
}
bool Session::startBoard(unsigned number,unsigned place,int driver) {
    if (boarding || !canBoard(number,place,driver)) return false;
    // RPC 26 announces an attempt. Keep sending on-foot sync until seated.
    uint8_t data[]={uint8_t(number),uint8_t(number>>8),uint8_t(place!=0)};
    rpc(26,data,sizeof data);
    if (!live()) return false;
    boarding=number;
    boardSeat=place;
    boardingDriver=driver;
    action={};
    return true;
}
bool Session::finishBoard() {
    const unsigned number=boarding,place=boardSeat;
    const bool ready=number && canBoard(number,place);
    boarding=boardSeat=0;
    boardingDriver=-1;
    if (!ready) return false;
    previousSeat=-1;
    manualSeat=true;
    seatChanged=now;
    sync=now-sendInterval(true);
    riding=number;
    seat=place;
    trigger=sight=false;
    aimSent=now-settings.aimMs;
    return true;
}
void Session::clearSeat() {
    if (riding && !seat) {
        const auto* v=vehicle(riding);
        lastDriven=v && !v->deathReported ? riding : 0;
    }
    damageVehicle=0;
    riding=seat=boarding=boardSeat=0;
    boardingDriver=previousSeat=-1;
    manualSeat=serverPlacement=exitRequested=false;
    launch=linear=angular={};
    trigger=sight=false;
    resetKeys();
}
void Session::exitCar() {
    if (!riding) return;
    uint8_t data[]={uint8_t(riding),uint8_t(riding>>8)};
    clearSeat();
    rpc(154,data,sizeof data);
}
static void writeRotation(Bits& b,const Spawn& pos) {
    float q[4];
    wireRotation(pos,q);
    for (float x:q) { uint32_t word; memcpy(&word,&x,4); b.le(4,word); }
}
void Session::reportDamage(const VehicleDamage& damage) {
    auto* v=vehicle(riding);
    if (!v || seat || phase!=Phase::Playing || v->damageDirty || spectating || wasted) return;
    // CLocalPlayer::ProcessVehicleDamage snapshots the first driver frame.
    if (damageVehicle!=riding) {
        damageVehicle=riding;
        v->damage=damage;
        return;
    }
    if (v->damage==damage) return;
    uint8_t bytes[12]{};
    Bits b(bytes,sizeof bytes);
    b.le(2,riding); b.le(4,damage.panels); b.le(4,damage.doors);
    b.le(1,damage.lights); b.le(1,damage.tyres);
    v->damage=damage;
    rpc(106,bytes,sizeof bytes);
}
void Session::resetSync() {
    resetPickupContacts();
    resetKeys();
    sentKeys={};
    lastMovement[0]=0;
    memset(lastAim,0,sizeof lastAim);
    aimSent=now;
}

// CLocalPlayer::NeedsToSendOnfootData / NeedsToSendIncarData.
// Inspect the oldest edge without consuming it on rate-limited frames.
bool Session::controlsChanged() const {
    if (!sampled || keyVehicle!=riding || keySeat!=seat) return false;
    const auto& next=edgeCount ? edges[0] : heldKeys;
    return next.buttons!=sentKeys.buttons || next.x!=sentKeys.x ||
           next.y!=sentKeys.y || next.extra!=sentKeys.extra;
}

// CLocalPlayer::HasDataChanged. Keep the movement heartbeat independent
// of camera changes so a moving camera cannot starve position updates.
void Session::publishMovement(const uint8_t* packet,unsigned bytes,bool force) {
    if (force || now-movementSent>500 || memcmp(lastMovement,packet,bytes)) {
        memcpy(lastMovement,packet,bytes);
        movementSent=now;
        message(packet,bytes*8,false);
    }
}

void Session::sampleKeys(KeySample keys) {
    if (riding!=keyVehicle || seat!=keySeat) resetKeys();
    keyVehicle=riding;
    keySeat=seat;
    sampled=true;
    auto direction=[](int v) { return (v>0)-(v<0); };
    if (heldKeys.buttons!=keys.buttons || heldKeys.extra!=keys.extra ||
        direction(heldKeys.x)!=direction(keys.x) || direction(heldKeys.y)!=direction(keys.y)) {
        // On overload favour current controls over replaying stale actions.
        if (edgeCount==8) edgeCount=0;
        edges[edgeCount++]=keys;
    } else if (edgeCount) edges[edgeCount-1]=keys;
    heldKeys=keys;
}

KeySample Session::takeKeys() {
    if (riding!=keyVehicle || seat!=keySeat) resetKeys();
    if (!edgeCount) return heldKeys;
    KeySample first=edges[0];
    --edgeCount;
    memmove(edges,edges+1,edgeCount*sizeof(*edges));
    return first;
}

// The player sync fields are bytes. Retain a positive health byte until
// the local death state is reached, even for a fractional server correction.
static uint8_t syncHealth(float hp) {
    return hp>0 ? uint8_t(fminf(255,fmaxf(1,hp))) : 0;
}
void Session::drive(const Spawn& pos,const float* velocity,float hp,int steering,int keys) {
    auto* v=vehicle(riding);
    if (!v || phase!=Phase::Playing || !inWorld(pos.x,pos.y,pos.z)) return;
    const bool destroyed=!seat && !hp && v->hp>0;
    // Send a severe impact before the rider releases the seat via RPC 154.
    const bool crash=!seat && hp<v->hp &&
        hypotf(velocity[0]-v->velocity[0],velocity[1]-v->velocity[1])>8;
    if (!seat) {
        v->pos=pos; v->hp=hp; v->turnRate=v->acceleration=0; v->driverId=65535;
        for (auto& w:v->angular) w=0;
        memcpy(v->velocity,velocity,sizeof v->velocity);
    }
    if (!destroyed && !crash && (seat || !controlsChanged()) && now-sync<sendInterval(true)) return;
    sync=now;
    uint8_t data[64]={uint8_t(seat ? 211 : 200)};
    Bits b(data,sizeof data);
    b.le(1,data[0]); b.le(2,riding);
    // Passenger sync stores drive-by in bit 6 of the seat byte.
    // Keep the on-foot selection intact while slot 4 is in use.
    const bool cuffed=seat && action.special==24;
    const int weapon=!cuffed && (sight || trigger) ? gear.at(4) : 0;
    const auto pad=takeKeys();
    sentKeys=pad;
    if (sampled) {
        steering=pad.x;
        keys=pad.buttons | (keys&(64|256)) | (weapon ? 0 : keys&4);
    }
    const unsigned packed=weapon | (pad.extra<<6);
    // With raw controls, distinguish held fire from simulated nitro.
    // Scripted clients without a pad still signal shots via trigger.
    if (cuffed || (weapon && !sampled)) keys&=~4;
    if (weapon && trigger) keys|=4;
    trigger=false;
    if (seat) {
        b.le(1,seat | (weapon ? 64 : 0) | (cuffed ? 128 : 0)); b.le(1,packed);
        b.le(1,syncHealth(health)); b.le(1,uint8_t(armour));
    }
    b.le(2,steering); b.le(2,pad.y); b.le(2,keys);
    if (!seat) writeRotation(b,pos);
    auto put=[&](float x) { uint32_t word; memcpy(&word,&x,4); b.le(4,word); };
    Spawn at=pos;
    if (seat && targetFrame) targetFrame(id,false,at);
    put(at.x); put(at.y); put(at.z);
    if (!seat) {
        for (int i=0;i<3;i++) put(velocity[i]/50);
        put(float(hp));
        b.le(1,syncHealth(health)); b.le(1,uint8_t(armour)); b.le(1,packed);
        if (v->railEngine()) {
            float h=pos.angle*.01745329252f;
            float speed=((velocity[1]*cosf(h)-velocity[0]*sinf(h))*cosf(pos.pitch)+velocity[2]*sinf(pos.pitch))/50;
            memcpy(&v->thrustOrTrainSpeed,&speed,4);
        }
        b.le(1,v->siren); b.le(1,v->landingGear); b.le(2,v->trailer); b.le(4,v->thrustOrTrainSpeed);
    }
    // 200/211 are unreliable. A stationary shuffle otherwise has only one
    // chance to arrive before the 500 ms heartbeat. Re-sample the current
    // seat at the next two network intervals, never replay an old packet.
    const unsigned interval=sendInterval(true);
    const bool confirmSeat=manualSeat && now-seatChanged<3*interval && now-movementSent>=interval;
    if (b.ok) publishMovement(data,b.bytes(),destroyed || crash || (keys&4) || confirmSeat);
}
// Empty vehicles send right and forward axes. Trailers use WXYZ like drivers.
void Session::motion(unsigned number,const Spawn& pos,const float* velocity,const float* turn,
                     float hp,bool trailer,bool final) {
    auto* v=vehicle(number);
    if (!v || phase!=Phase::Playing || driven(number) || !inWorld(pos.x,pos.y,pos.z) ||
        !std::isfinite(pos.angle+pos.pitch+pos.roll)) return;
    auto* cab=vehicle(riding);
    if (trailer && (!cab || seat || cab->trailer!=number)) return;
    if (!trailer) {
        if (seat && riding!=number) return;
        if (hasTractor(cars,MaxCars,waitingCars,number)) return;
    }
    for (int i=0;i<3;i++) if (!std::isfinite(velocity[i]+turn[i])) return;
    // Bullet damage can republish this car before the next physics tick.
    // Keep the local snapshot coherent even on rate-limited frames.
    v->pos=pos;
    v->loose=false;
    v->driverId=65535;
    v->turnRate=v->acceleration=0;
    v->updated=now;
    for (int i=0;i<3;i++) {
        v->velocity[i]=velocity[i];
        v->angular[i]=turn[i];
    }
    v->hp=hp;
    if (!final && now-v->sentMotion<sendInterval(trailer || riding)) return;
    v->sentMotion=now;
    uint8_t data[68]{};
    Bits b(data,sizeof data);
    b.le(1,trailer ? 210 : 209);
    b.le(2,number);
    auto put=[&](float x) { uint32_t word; memcpy(&word,&x,4); b.le(4,word); };
    if (!trailer) {
        b.le(1,riding==number ? seat : 0);
        float h=pos.angle*.01745329252f,c=cosf(h),s=sinf(h);
        float p=sinf(pos.pitch),q=cosf(pos.pitch),r=sinf(pos.roll),t=cosf(pos.roll);
        put(c*t-s*p*r); put(s*t+c*p*r); put(-q*r);
        put(-s*q); put(c*q); put(p);
    }
    put(pos.x); put(pos.y); put(pos.z);
    if (trailer) writeRotation(b,pos);
    for (int i=0;i<3;i++) put(velocity[i]/50);
    for (int i=0;i<3;i++) put(fminf(1,fmaxf(-1,turn[i]/50)));
    if (!trailer) put(float(hp));
    if (b.ok) message(data,b.pos,false);
}
void Session::motionSync(const uint8_t* p,unsigned n,uint16_t serial) {
    bool trailer=*p==210;
    if (phase!=Phase::Playing || n!=(trailer ? 57u : 70u)) return;
    unsigned who=integer(p+1,2);
    auto* r=incomingPeer(who);
    auto* v=incomingCar(integer(p+3,2));
    if (!r || !v || driven(v->id) || v->staleMotion(serial,now)) return;
    if (auto* driver=incomingPeer(v->driverId); driver && driver->car==v->id &&
        !driver->seat && driver->health>0) return;
    unsigned at=5;
    auto get=[&]() { float f=real(p+at); at+=4; return f; };
    Spawn pos{};
    auto position=[&]() { pos.x=get(); pos.y=get(); pos.z=get(); };
    if (trailer) {
        auto* cab=incomingCar(r->car);
        if (!cab || r->seat || cab->driverId!=who || cab->trailer!=v->id) return;
        position();
        float w=get(),x=get(),y=get(),z=get();
        if (!(fabsf(w*w+x*x+y*y+z*z-1)<.02f)) return;
        pos.angle=-57.29578f*atan2f(2*(w*z-x*y),1-2*(z*z+x*x));
        pos.pitch=asinf(fminf(1,fmaxf(-1,2*(w*x+y*z))));
        pos.roll=atan2f(2*(w*y-x*z),1-2*(x*x+y*y));
    } else {
        if (hasTractor(cars,MaxCars,waitingCars,v->id)) return;
        unsigned place=p[at++];
        if (place && (r->car!=v->id || place!=r->seat)) return;
        float x=get(),y=get(),z=get(),u=get(),a=get(),b=get();
        if (!(fabsf(x*x+y*y+z*z-1)<.03f && fabsf(u*u+a*a+b*b-1)<.03f &&
              fabsf(x*u+y*a+z*b)<.03f)) return;
        pos.angle=atan2f(-u,a)*57.29578f;
        pos.pitch=asinf(fminf(1,fmaxf(-1,b)));
        pos.roll=atan2f(-z,x*a-y*u);
        position();
    }
    if (!inWorld(pos.x,pos.y,pos.z)) return;
    float speed[3],turn[3];
    for (float& f:speed) { f=get()*50; if (!(fabsf(f)<=500)) return; }
    for (float& f:turn) { f=get()*50; if (!(fabsf(f)<=100)) return; }
    float hp=trailer ? float(v->hp) : get();
    if (!(hp>=0 && hp<=65535)) return;
    v->pos=pos; v->hp=hp; v->updated=now;
    v->turnRate=v->acceleration=0; v->driverId=65535;
    v->source=who; v->stampMotion(serial,now); v->loose=true;
    memcpy(v->velocity,speed,sizeof speed);
    memcpy(v->angular,turn,sizeof turn);
}
void Session::carSync(const uint8_t* p,unsigned n,uint16_t serial) {
    if (phase!=Phase::Playing || n<5) return;
    Bits b(p+1,n-1);
    auto* r=incomingPeer(b.le(2));
    auto* v=incomingCar(b.le(2));
    if (!r || !v || (r->synced && uint16_t(serial-r->serial-1)>=32767)) return;
    if (r->doorSerial>=0 && now-r->doorTime<=6000 &&
        uint16_t(serial-r->doorSerial-1)>=32767) return;
    Spawn pos=v->pos;
    pos.skin=r->to.skin;
    unsigned place=0,hp,shield,weapon,keys;
    bool driveBy=false,cuffed=false;
    float speed=0;
    auto get=[&]() { uint32_t word=b.le(4); float f; memcpy(&f,&word,4); return f; };
    // Two locally completed changes can cross before either peer sees
    // the other's 200/211. Never displace an established or forced seat.
    auto resolveSeat=[&]() {
        if (!hp || riding!=v->id || seat!=place) return true;
        if (!manualSeat || now-seatChanged>500 || unsigned(r->id)>id) {
            r->serial=serial;
            r->synced=true;
            r->door={};
            return false;
        }
        if (previousSeat>=0 && unsigned(previousSeat)<=v->passengers() &&
            !seatBusy(riding,previousSeat,r->id)) {
            seat=previousSeat;
            manualSeat=false;
            trigger=sight=false;
            sync=now-sendInterval(true);
            aimSent=now-settings.aimMs;
        } else exitCar();
        return true;
    };
    if (*p==211) {
        const unsigned flags=b.le(1);
        cuffed=(flags&128)!=0;
        driveBy=!cuffed && (flags&64)!=0;
        place=flags&63;
        if (!place || place>v->passengers()) return;
        weapon=b.le(1)&63;
        hp=b.le(1); shield=b.le(1);
        b.le(4); keys=b.le(2);
        pos.x=get(); pos.y=get(); pos.z=get();
        if (!b.ok || !inWorld(pos.x,pos.y,pos.z)) return;
        // A missed exit must not render two passengers in the same seat.
        // Check ordering before displacing anyone, including the local rider.
        auto* old=findSeatClaim(peers,waitingPeers,[&](const Remote& other) {
            return &other!=r && other.car==v->id && other.seat==place;
        });
        if (old && old->synced && uint16_t(serial-old->serial-1)>=32767) return;
        if (!resolveSeat()) return;
        if (old) {
            old->car=old->seat=0;
            old->speed=0;
            old->cuffed=old->aiming=old->attacking=false;
            old->door={};
            old->serial=serial;
            old->synced=true;
        }
    } else {
        int16_t steering=int16_t(b.le(2)); b.le(2); keys=b.le(2);
        driveBy=(keys&(256|64|4))!=0;
        unsigned signs=b.bits(4);
        auto component=[&](unsigned bit) { return b.le(2)*((signs&bit) ? -1.f : 1.f)/65535.f; };
        float x=component(4),y=component(2),z=component(1);
        float w2=1-x*x-y*y-z*z;
        if (w2<-.001f) return;
        float w=sqrtf(fmaxf(0,w2))*((signs&8) ? -1.f : 1.f);
        pos.angle=-57.29578f*atan2f(2*(w*z-x*y),1-2*(z*z+x*x));
        pos.pitch=asinf(fminf(1,fmaxf(-1,2*(w*x+y*z))));
        pos.roll=atan2f(2*(w*y-x*z),1-2*(x*x+y*y));
        pos.x=get(); pos.y=get(); pos.z=get();
        speed=get();
        float velocity[3]{};
        if (speed>.00001f) for (float& axis:velocity) axis=(b.le(2)/32767.5f-1)*speed*50;
        int body=b.le(2);
        unsigned pair=b.le(1);
        hp=(pair>>4)==15 ? 100 : (pair>>4)*7;
        shield=(pair&15)==15 ? 100 : (pair&15)*7;
        weapon=b.le(1)&63;
        bool siren=b.bits(1)!=0;
        bool gearDown=b.bits(1)!=0;
        uint32_t auxiliary=b.bits(1) ? b.le(4) : 0;
        if (v->railEngine()) {
            float rate;
            memcpy(&rate,&auxiliary,sizeof rate);
            if (!(fabsf(rate)<=100.f)) return;
        }
        unsigned trailer=b.bits(1) ? b.le(2) : 0;
        if (!b.ok || !inWorld(pos.x,pos.y,pos.z) || !(speed>=0 && speed<=100) ||
            v->staleMotion(serial,now) || !resolveSeat()) return;
        if (riding!=v->id || seat) {
            v->steering=steering;
            v->landingGear=gearDown;
            v->thrustOrTrainSpeed=auxiliary;
            v->remoteHandbrake=(keys&128)!=0;
            v->remoteBrake=(keys&32)!=0 || v->remoteHandbrake;
            v->remoteBoost=(keys&12)==12 && !weapon;
            v->siren=siren;
            v->sirenDirty=true;
            const bool newTow=v->trailer!=trailer || v->driverId!=unsigned(r->id);
            if (hitch(v->id,trailer) && trailer && newTow) {
                // A late 210 from an earlier stint by the same driver
                // must not move a newly reattached trailer.
                if (auto* tow=incomingCar(trailer)) {
                    tow->loose=false;
                    if (!tow->staleMotion(serial,now)) tow->stampMotion(serial,now);
                }
            }
            if (v->driverId!=unsigned(r->id)) {
                // A lost exit must not leave two drivers in the same seat.
                if (auto* old=incomingPeer(v->driverId); old && old->car==v->id && !old->seat) {
                    old->car=0;
                    old->speed=0;
                    old->aiming=old->attacking=false;
                    old->door={};
                    old->serial=serial;
                    old->synced=true;
                }
            }
            v->stampMotion(serial,now);
            if (lastDriven==v->id) lastDriven=0;
            v->driverSnapshot(r->id,pos,velocity,now);
            v->hp=body;
        }
    }
    if (r->car && (place || r->car!=v->id)) releaseDriver(incomingCar(r->car),*r,serial,now);
    r->from=r->to=pos;
    for (auto& axis:r->travel) axis=0;
    r->action={}; r->animation=r->animationFlags=0;
    r->door={};
    r->surf={};
    r->car=v->id; r->seat=place; r->cuffed=cuffed;
    r->speed=speed*50; r->health=hp; r->armour=shield; r->syncWeapon(weapon,serial,now);
    r->time=now; r->synced=true; r->serial=serial;
    r->aiming=driveBy && (r->weapon==28 || r->weapon==29 || r->weapon==32);
    r->attacking=r->aiming && (keys&4);
    // Driver look keys remain useful when AimSync was lost. Never
    // overwrite a recent aim or bullet direction with the coarse side.
    if (!place && r->aiming && !((r->hasAim || r->shotSeen) && now-r->aimTime<500)) {
        const int side=int(bool(keys&256))-int(bool(keys&64));
        r->aimHeading=pos.angle*.01745329252f+side*1.57079633f;
        r->pitch=0;
    }
    r->contact=false;
}
void Session::die(unsigned killer,int weapon) {
    closeEditor(true);
    clearSeat();
    health=0;
    // Keep streaming the world and remote actors until the server approves
    // a spawn. The class picker is a separate state, not the death screen.
    started=died=now;
    wasted=true;
    downAt=2500;
    resetSync();
    drunk=0;
    steering={};
    cameraDrunk=-1;
    moved=turned=trigger=sight=false; repeatWeapon=0;
    action={};
    armour=0;
    gear={};
    gearChanged=resetGear=true;
    uint8_t death[]={uint8_t(weapon),uint8_t(killer),uint8_t(killer>>8)};
    rpc(53,death,sizeof death);
}
unsigned Session::bodyPart(int player,const float* local,bool crouched) const {
    if (posePart) {
        unsigned part=posePart(player,local);
        if (part>=3 && part<=9) return part;
    }
    return hitPart(local[0],local[2],crouched);
}
void Session::shoot(int target,int weapon,const float* origin,const float* hit,unsigned car) {
    if (wasted || spectating || phase!=Phase::Playing || !shotDamage(weapon) || (riding ? gear.at(4) : gear.selected)!=weapon) return;
    auto* victim=target<0 ? nullptr : findRemote(target);
    uint8_t data[41]={206,0,255,255};
    memcpy(data+4,origin,12);
    memcpy(data+16,hit,12);
    float offset[3]{};
    auto* vehicleHit=car && car!=riding ? vehicle(car) : nullptr;
    if (vehicleHit && !visibleCar(*vehicleHit)) return;
    if (vehicleHit && protectedVehicle(car,id)) vehicleHit=nullptr;
    if (victim && teammate(target)) victim=nullptr;
    if (vehicleHit || (victim && victim->health>0)) {
        Spawn pos=vehicleHit ? vehicleHit->pos : victim->sample(now);
        const unsigned number=vehicleHit ? car : unsigned(target);
        if (targetFrame) targetFrame(number,vehicleHit!=nullptr,pos);
        data[1]=vehicleHit ? 2 : 1;
        data[2]=uint8_t(number); data[3]=uint8_t(number>>8);
        offset[0]=hit[0]-pos.x; offset[1]=hit[1]-pos.y; offset[2]=hit[2]-pos.z;
        if (settings.lagComp==1) HitFrame(pos).local(offset);
        memcpy(data+28,offset,12);
        if (settings.lagComp!=1) HitFrame(pos).local(offset);
    }
    if (vehicleImpact) {
        auto* v=vehicleHit ? vehicleHit : victim && victim->car ? vehicle(victim->car) : nullptr;
        if (v && v->hp && v->id!=riding && !protectedVehicle(v->id,id)) vehicleImpact(*v,origin,hit);
    }
    data[40]=weapon;
    if (settings.lagComp) message(data,sizeof data*8,false);
    if (live() && vehicleHit && vehicleHit->hp>0 && !driven(car) && !seat) {
        // An empty car has no driver to relay the hit. The server decides
        // whether to accept this shooter's unoccupied vehicle update.
        if (tyreHit && tyreHit(*vehicleHit,offset,true)) return;
        vehicleHit->hp=fmaxf(1,vehicleHit->hp-roundf(shotDamage(weapon)));
        vehicleHit->hitBy=id;
        vehicleHit->hitWeapon=weapon;
        motion(car,vehicleHit->pos,vehicleHit->velocity,vehicleHit->angular,vehicleHit->hp,false,true);
    }
    if (live() && !car && target>=ActorBase) {
        if (auto* a=findActor(target-ActorBase)) {
            float rel[]={hit[0]-a->pos.x,hit[1]-a->pos.y,hit[2]-a->pos.z};
            HitFrame(a->pos).local(rel);
            impact(id,target,weapon,shotDamage(weapon),bodyPart(target,rel,false));
        }
    }
    if (live() && data[1]==1) {
        victim->hitTime=now;
        victim->hitPart=bodyPart(target,offset,victim->action.special==1);
        damage(false,target,shotDamage(weapon),weapon,victim->hitPart);
    }
}
// Without packet 206 each client replays the remote fire control against
// its current world. Do not rewind poses or emit a second GIVE report.
void Session::replayShot(Remote& r,const Spawn& centre,const HitPose& body,float range,unsigned interval) {
    if (settings.lagComp || phase!=Phase::Playing || wasted || spectating || !r.synced ||
        !r.attacking || r.cuffed || r.health<=0 || !r.hasAim || r.weaponState==3 ||
        now-r.aimTime>200 || now-r.time>150 || !shotDamage(r.weapon) || range<=0) return;
    if (r.shotSeen && (r.lastBullet==r.aimSerial ||
        (r.shotWeapon==r.weapon && now-r.shotTime<interval))) return;
    const auto* start=r.aimOrigin;
    if (hypotf(start[0]-r.to.x,start[1]-r.to.y)>12 || fabsf(start[2]-r.to.z)>12) return;
    r.shotSeen=r.fired=true;
    r.shotCancelled=false;
    r.shotTime=now;
    r.shotWeapon=r.weapon;
    r.lastBullet=r.aimSerial;
    const float c=cosf(r.pitch);
    const float direction[]={-sinf(r.aimHeading)*c,cosf(r.aimHeading)*c,-sinf(r.pitch)};
    float ray[]={direction[0],direction[1],direction[2]};
    float point[]={start[0]-centre.x,start[1]-centre.y,start[2]-centre.z};
    const HitFrame frame(centre);
    frame.local(ray);
    frame.local(point);
    const unsigned part=body.trace(point,ray,range);
    float local[3]{};
    auto* v=traceVehicle ? traceVehicle(start,direction,r.car,part ? riding : 0,range,local) : nullptr;
    const float end[]={start[0]+direction[0]*range,start[1]+direction[1]*range,start[2]+direction[2]*range};
    const bool blocked=(part || v) && ((shotBlocked && shotBlocked(start,end)) ||
        (dynamicCover && dynamicCover(start,end,r.car,v ? v->id : riding,now,{})));
    if (shotEffect) shotEffect(r.weapon,start,end,blocked ? 0 : v ? 2 : part ? 1 : 0);
    if (blocked) return;
    if (v) {
        if (!v->hp || v->id==r.car || protectedVehicle(v->id,r.id)) return;
        if (vehicleImpact) vehicleImpact(*v,start,end);
        driverHit(*v,r,r.weapon,shotDamage(r.weapon),local);
    } else if (part) impact(r.id,id,r.weapon,shotDamage(r.weapon),part);
}
// Empty cars are handled by the shooter. Occupied cars have one damage authority.
void Session::driverHit(Vehicle& v,const Remote& shooter,unsigned weapon,float amount,const float* offset) {
    if (v.id!=riding || seat || shooter.car==riding || !v.hp || wasted || spectating) return;
    if (tyreHit && tyreHit(v,offset,false)) return;
    v.hp=fmaxf(1,v.hp-roundf(amount));
    v.hitBy=shooter.id;
    v.hitWeapon=weapon;
}
void Session::bullet(const uint8_t* p,unsigned n,uint16_t serial) {
    if (!settings.lagComp || phase!=Phase::Playing || n!=43 || p[3]>4) return;
    auto* r=findRemote(integer(p+1,2));
    int weapon=p[42];
    float amount=shotDamage(weapon);
    if (!r || !amount) return;
    const uint16_t advance=serial-r->lastBullet;
    const bool late=r->shotSeen && advance>=0x8000;
    const uint16_t age=r->lastBullet-serial;
    if (r->shotSeen && !advance) return;
    if (late && (age>16 || now-r->shotTime>150 ||
                 (r->previousBullets & (1u<<(age-1))))) return;
    float x=real(p+6),y=real(p+10),z=real(p+14);
    float tx=real(p+18),ty=real(p+22),tz=real(p+26);
    if (!inWorld(x,y,z) || !inWorld(tx,ty,tz) || hypotf(x-tx,y-ty)>350 || fabsf(tz-z)>350) return;
    if (hypotf(x-r->to.x,y-r->to.y)>12 || fabsf(z-r->to.z)>12) {
        // Passenger packets can go missing while driver sync continues.
        // Require a recent occupied seat and a newer, live driver position
        // close to the muzzle. Never move the ray or the victim.
        const auto* cab=r->seat && r->car ? vehicle(r->car) : nullptr;
        if (!cab || !r->health || !r->aiming || r->cuffed || !cab->hp || cab->correction ||
            (weapon!=28 && weapon!=29 && weapon!=32) ||
            cab->loose || cab->driverId==65535 || now-r->time>500 ||
            now-cab->updated>150 || now-cab->updated>=now-r->time ||
            hypotf(x-cab->pos.x,y-cab->pos.y)>4 || fabsf(z-cab->pos.z)>3) return;
    }
    const float start[]={x,y,z},reported[]={tx,ty,tz};
    float offset[]={real(p+30),real(p+34),real(p+38)};
    // CRemotePlayer::UpdateBullet rejects self hits and out-of-bounds
    // entity offsets before changing the shooter's weapon or fire state.
    if (p[3]==1 && integer(p+4,2)==unsigned(r->id)) return;
    for (float v:offset) if (!std::isfinite(v) || (p[3] && fabsf(v)>300)) return;
    const float wireOffset[]={offset[0],offset[1],offset[2]};
    const unsigned number=integer(p+4,2);
    ImpactTime time{};
    const auto* car=p[3]==2 ? vehicle(number) : nullptr;
    if (car && !visibleCar(*car)) return;
    if (auto* source=vehicle(r->car); source && !visibleCar(*source)) return;
    auto* peer=p[3]==1 && number!=id ? findRemote(number) : nullptr;
    const auto* centre=car ? &car->pos : peer ? &peer->to :
        p[3]==1 && number==id && footPoseValid && !riding ? &footPose : nullptr;
    Spawn frame{};
    if (targetFrame && (car || p[3]==1) && targetFrame(number,car!=nullptr,frame)) centre=&frame;
    if (centre) {
        const float radius=car ? (car->passengers()>3 ? 13.f : 8.f) : 2.f;
        if (!(hypotf(offset[0],offset[1])<=radius && fabsf(offset[2])<=(car ? 5.f : 2.f))) return;
        float delta[]={offset[0],offset[1],offset[2]};
        const bool matched=car && pastVehicle && pastVehicle(number,reported,offset,settings.lagComp,now,time);
        if (settings.lagComp==1) HitFrame(*centre).world(delta);
        else if (matched) {
            for (int i=0;i<3;++i) delta[i]=offset[i];
            HitFrame(*centre).world(delta);
        } else HitFrame(*centre).local(offset);
        tx=centre->x+delta[0]; ty=centre->y+delta[1]; tz=centre->z+delta[2];
    }
    // Consume even blocked hits once. A reordered hit can deal damage
    // without rewinding the weapon, reload, recoil or aim animation.
    if (late) {
        r->previousBullets|=1u<<(age-1);
    } else {
        r->previousBullets=r->shotSeen && advance<=16
            ? uint16_t((unsigned(r->previousBullets)<<advance) | (1u<<(advance-1))) : 0;
        r->lastBullet=serial;
        r->shotSeen=true;
        r->shotTime=now;
        r->fired=true;
        r->shotWeapon=weapon;
        const bool current=!r->synced || uint16_t(serial-r->serial-1)<32767;
        if (current) r->weapon=weapon;
        r->shotCancelled=r->weapon!=weapon || r->health<=0 ||
            (r->weaponState==3 && r->aimSeen && now-r->aimTime<500 && uint16_t(serial-r->aimSerial-1)>=32767);
        // A newer AimSync may already have arrived. Still process damage once.
        if (r->weapon==weapon && (!r->aimSeen || now-r->aimTime>=500 || uint16_t(serial-r->aimSerial-1)<32767)) {
            r->weaponState=0;
            const float horizontal=hypotf(tx-x,ty-y);
            if (horizontal>.00001f) r->aimHeading=atan2f(x-tx,ty-y);
            r->pitch=atan2f(z-tz,horizontal);
            r->aimTime=now;
        }
    }
    const unsigned targetCar=p[3]==2 ? number : number==id ? riding : peer ? peer->car : 0;
    // Recheck the original ray, never a ray extended to the new position.
    const bool targeted=p[3]==1 || p[3]==2;
    const bool wall=targeted && shotBlocked && shotBlocked(start,reported);
    const unsigned part=!wall && p[3]==1 && number==id && health>0 && pastPart && !moved && !wasted && !spectating
        ? pastPart(reported,wireOffset,settings.lagComp,now,time) : 0;
    const bool blocked=wall || (targeted && dynamicCover && dynamicCover(start,reported,r->car,targetCar,now,time));
    if (shotEffect && p[3]<=4) {
        const float end[]={tx,ty,tz};
        shotEffect(weapon,start,blocked ? reported : end,blocked ? 0 : p[3]);
    }
    if (blocked) return;
    if (peer && peer->health>0) {
        peer->hitTime=now;
        peer->hitPart=bodyPart(number,offset,peer->action.special==1);
    }
    if (vehicleImpact && (p[3]==2 || p[3]==1)) {
        auto* v=vehicle(targetCar);
        const float impact[]={tx,ty,tz};
        if (v && v->hp && v->id!=r->car && !protectedVehicle(v->id,r->id))
            vehicleImpact(*v,start,impact);
    }
    // Only the driver publishes car health in packet 200. Passengers
    // and observers wait for that update instead of applying damage twice.
    if (p[3]==2) {
        auto* v=vehicle(integer(p+4,2));
        if (!v || v->id!=riding || seat || r->car==riding || !v->hp || wasted || spectating) return;
        if (protectedVehicle(v->id,r->id)) return;
        const float radius=v->passengers()>3 ? 13.f : 8.f;
        if (!(hypotf(tx-v->pos.x,ty-v->pos.y)<=radius && fabsf(tz-v->pos.z)<=5 &&
              hypotf(real(p+30),real(p+34))<=radius && fabsf(real(p+38))<=5)) return;
        driverHit(*v,*r,weapon,amount,offset);
        return;
    }
    if (p[3]!=1 || integer(p+4,2)!=id || health<=0) return;
    float ox=offset[0],oy=offset[1],oz=offset[2];
    if (!(hypotf(ox,oy)<2 && fabsf(oz)<2)) return;
    impact(r->id,id,weapon,amount,part>=3 && part<=9 ? part : bodyPart(id,offset,footDuck && !riding));
}
void Session::impact(int attacker,int target,int weapon,float amount,int part,bool stealth) {
    if (wasted || spectating || phase!=Phase::Playing || !(amount>0 && amount<=200)) return;
    // The paired knife finisher is the sole team damage exception.
    if (stealth && (weapon!=4 || part!=3 || attacker==target || target>=1000)) return;
    if (!stealth && ((attacker==int(id) && teammate(target)) || (target==int(id) && teammate(attacker)))) return;
    if (target>=ActorBase) {
        auto* a=findActor(target-ActorBase);
        if (a && attacker==int(id) && !a->invulnerable && a->health>0 && part>=3 && part<=9)
            damage(false,a->id,amount,weapon,part,true);
        return;
    }
    if (target!=int(id)) {
        if (attacker==int(id) && target>=0 && findRemote(target)) damage(false,target,amount,weapon,part);
        return;
    }
    if (health<=0 || (attacker!=int(id) && !findRemote(attacker))) return;
    if (attacker==int(id)) attacker=65535;
    lastAttacker=attacker;
    lastWeapon=weapon;
    lastPart=part;
    hitTime=now;
    damage(true,attacker,amount,weapon,part);
    if (!live()) return;
    if (recordHit) recordHit(attacker,weapon);
    // Preserve fractional weapon damage across integer SCM health updates.
    const float total=amount+damageRemainder;
    int points=int(lroundf(total));
    damageRemainder=total-points;
    if (stealth) { knifeDeath=true; health=0; }
    else if (settings.instagib && attacker!=65535 && shotDamage(weapon)) health=0;
    else if (weapon==53 || weapon==54) health-=points; // Drowning and falls bypass body armour.
    else if (applyHit) applyHit(health,armour,points);
    else {
        float absorbed=fminf(points,armour);
        armour-=absorbed;
        health-=points-absorbed;
    }
    if (health<=0) die(attacker,weapon);
}
// PlayerFootSync (207), client-to-server layout. The wire has an actor
// centre, WXYZ quaternion and velocity in units per 50 Hz simulation tick.
void Session::onFoot(float x, float y, float z, float angle, float speed,unsigned animation,float travelOffset,Surf surf,float climbRate,GaitKey gait) {
    if (wasted || spectating || riding || phase != Phase::Playing ||
        (!controlsChanged() && now-sync<sendInterval(false)) ||
        !inWorld(x,y,z+.9f) || !std::isfinite(angle + speed + travelOffset + climbRate))
        return;
    sync = now;
    uint8_t packet[69] = {207};
    const float position[] = {x, y, z + .9f};
    const float rotation[] = {cosf(-angle * .5f), 0, 0, sinf(-angle * .5f)};
    const float travel=angle+travelOffset;
    const float velocity[] = {-sinf(travel) * speed / 50, cosf(travel) * speed / 50, climbRate/50};
    if (((animation>=1158 && animation<=1163) || animation==1069 || animation==1070) && speed>.01f) {
        int16_t axes[]={int16_t(lroundf(-128*sinf(travelOffset))),int16_t(lroundf(-128*cosf(travelOffset)))};
        memcpy(packet+1,axes,sizeof axes);
    }
    memcpy(packet + 7, position, sizeof position);
    memcpy(packet + 19, rotation, sizeof rotation);
    if (gear.selected!=repeatWeapon || now-releaseTime>=(repeatWeapon==16 ? 150u : 250u)) repeatWeapon=0;
    packet[5]=(sight ? 128 : 0) | (trigger || repeatWeapon ? 4 : 0);
    packet[65]=uint8_t(animation);
    packet[66]=uint8_t(animation>>8);
    if (animation) packet[67]=4;
    packet[37]=action.holding() ? 0 : gear.selected;
    // SPECIAL_ACTION_DUCK and the standard on-foot key mask.
    bool duck=animation==1274 || animation==1216 || animation==1158 || animation==1159 || animation==1069 || animation==1070;
    packet[38]=uint8_t(action.special ? action.special : duck ? 1 : 0);
    footPose={x,y,z+.9f,angle*57.29578f};
    footPoseValid=true;
    footDuck=packet[38]==1;
    // Skaters can share a run and sprint clip. Keys follow the controller.
    if (gait==GaitKey::Sprint) packet[5]|=8;
    if (animation==1197 || animation==1198) packet[5]|=32;
    if (gait==GaitKey::Walk || animation==1216) packet[6]|=4;
    const auto pad=takeKeys();
    sentKeys=pad;
    if (sampled) {
        memcpy(packet+1,&pad.x,2);
        memcpy(packet+3,&pad.y,2);
        memcpy(packet+5,&pad.buttons,2);
        if (trigger || repeatWeapon) packet[5]|=4;
        packet[37]|=pad.extra<<6;
    }
    trigger=false;
    packet[35] = syncHealth(health);
    packet[36] = uint8_t(armour);
    memcpy(packet + 39, velocity, sizeof velocity);
    unsigned support=surf.vehicle && vehicle(surf.vehicle) ? surf.vehicle : 0;
    if (!support && surf.object && scene.findSlot(surf.object)>=0)
        support=Surf::ObjectBase+surf.object;
    for (float v:surf.offset) if (!std::isfinite(v) || fabsf(v)>100.f) support=0;
    if (support) {
        memcpy(packet+51,surf.offset,sizeof surf.offset);
        packet[63]=uint8_t(support);
        packet[64]=uint8_t(support>>8);
    }
    publishMovement(packet,sizeof packet,packet[5]&4);
}
void Session::sendGear(bool targetChanged) {
    // CLocalPlayer::UpdateWeapons scans all 13 slots after 100 ms or
    // immediately when the selected weapon or either target changes.
    if (!targetChanged && gear.selected==sentGear.selected && now-gearSent<100) return;
    uint8_t slots[5+4*scm::Inventory::Slots]={204,uint8_t(targetPlayer),uint8_t(targetPlayer>>8),
                                           uint8_t(targetActor),uint8_t(targetActor>>8)};
    // 204 is unreliable. Repeat a delta once after a quiet interval,
    // always encoding current values, including slot and target clears.
    const bool repeat=gearRepeat && now-gearSent>=200;
    uint16_t changed=0;
    unsigned used=5;
    for (int i=0;i<scm::Inventory::Slots;i++) {
        int t=gear.at(i), ammo=gear.ammo(t);
        if (sentGear.at(i)!=t || sentGear.ammo(t)!=ammo) changed|=1u<<i;
        else if (!repeat || !(gearRepeat & (1u<<i))) continue;
        slots[used++]=i; slots[used++]=t;
        slots[used++]=uint8_t(ammo); slots[used++]=uint8_t(ammo>>8);
    }
    sentGear=gear;
    if (used>5 || targetChanged || repeat) {
        gearRepeat=changed | (repeat ? 0 : gearRepeat & 0x1fff) | (targetChanged ? 0x8000 : 0);
        gearSent=now;
        message(slots,used*8,false);
    }
}
void Session::service(uint32_t t,const char* password) {
    if (phase==Phase::Retry) {
        if (t-retryStart < (1000u<<retries)) return;
        const auto target=config;
        unsigned attempt=retries;
        join(target,t,password);
        retries=attempt;
        if (phase==Phase::Failed) retryable=true;
    }
    update(t);
    if (phase==Phase::Failed && retryable && retries<3) {
        unsigned attempt=retries+1;
        leave();
        retries=attempt;
        retryStart=t;
        phase=Phase::Retry;
    }
}
// CLocalPlayer::GetOnFootSendRate / GetInCarSendRate use
// CGame::CountUsedPlayerSlots. Local slots 2..209 are independent of
// server player IDs. Include streamed peers beyond the render budget.
unsigned Session::sendInterval(bool vehicle) const {
    if (settings.lan) return 15;
    unsigned used=waitingPeers.count;
    for (const auto& r:peers) if (r.id>=0) ++used;
    return (vehicle ? settings.carMs : settings.footMs)+used;
}
void Session::update(uint32_t t) {
    for (auto& d:cashDrops) if (d.amount && t-d.start>=30000) d={};
    if (phase==Phase::Retry) return;
    // The legacy client loses one point per processed frame.
    if (phase==Phase::Playing && drunk && t!=now) --drunk;
    for (auto& line:banners)
        if (*line.text && t-line.start>=line.duration) line.text[0]=0;
    for (auto& r:peers)
        if (*r.bubble.text && t-r.bubble.start>=r.bubble.duration) r.bubble.text[0]=0;
    now = t;
    // open.mp counts each acknowledged message, including range members.
    // Budget two units per ACK and five per millisecond (2500 ACKs/s).
    // Bank at most 100 ACKs between frames and finish the current datagram.
    // The server default is 3000/s. Keep gameplay and small lists unpaced.
    const unsigned elapsed=t-artworkAckTime;
    artworkAckTime=t;
    artworkAckDebt-=int(elapsed>100 ? 500 : elapsed*5);
    if (artworkAckDebt< -200) artworkAckDebt=-200;
    uint8_t buf[1502]; // one OMP checksum byte plus a truncation guard
    for (int i = 0; i < 32 && live(); i++) {
        if (config.dl && downloads.total>2000 && artworkAckDebt>0 &&
            downloads.received+unsigned(downloads.removedFirst)<downloads.total) break;
        int n = io.receive(buf, sizeof buf);
        if (n < 0)
            return fail("NETWORK ERROR",true);
        if (!n)
            break;
        receiveWire(buf,n);
    }
    // Drain first so objects promoted by destroys, camera or editor RPCs
    // enter the collision grid at the current pose, even on their first frame.
    scene.advance(t);
    if (!live())
        return;
    if (config.dl && downloads.stage!=Downloads::Idle) {
        unsigned action=0;
        uint32_t checksum=0;
        if (auto why=downloads.tick(config,now,action,checksum)) return fail(why);
        uint8_t payload[]={uint8_t(checksum),uint8_t(checksum>>8),uint8_t(checksum>>16),uint8_t(checksum>>24)};
        if (action==181) rpc(181,payload,4);
        if (action==182) rpc(182,payload,4);
        if (action==184) rpc(184);
        if (!live()) return;
    }
    if (passengerShop.car) {
        auto* driver=findRemote(passengerShop.driver);
        if (!seat || riding!=passengerShop.car || !driver || driver->seat ||
            driver->car!=riding || world.interior!=passengerShop.area) leavePassengerShop();
    }
    const unsigned timeout=rtt+4*variation;
    const unsigned delay=timeout<600 ? 600 : timeout>2500 ? 2500 : timeout;
    if (const char* why=inbox.expire(now,delay)) return fail(why,true);
    if (releasePending) {
        spawnPlayer();
        if (!live()) return;
    }
    preview.positionTrack.sample(preview.eye,now);
    preview.lookTrack.sample(preview.target,now);
    // open.mp Pawn Manager defaults to a 12 s GMX delay. Keep the
    // ordinary silence timeout, but allow longer for a live server to reload.
    // Allow the initial manifest to span multiple receive windows.
    const uint32_t setupTimeout=restarting ? 60000 : 10000 + (downloads.total>2000 ? downloads.total/2 : 0);
    // A live server can wait for credentials or a menu selection before
    // answering a request. Keep the transport silence deadline independent.
    if ((phase==Phase::LoadingClass || phase==Phase::Spawning) &&
        (dialog.id>=0 || menu() || selecting || spectating)) started=now;
    if (now - last > 10000 ||
        ((phase!=Phase::Selecting && phase!=Phase::ClassDenied && phase!=Phase::Playing) && now-started>setupTimeout)) {
        return fail("SESSION TIMEOUT",true);
    }
    if (phase == Phase::Opening && now - sent >= 1000) {
        if (omp.negotiated) return fail("OMP ENCRYPTED REPLY TIMEOUT",true);
        if (omp.requested && now-started>=3000) return fail("OMP ENCRYPTION UNAVAILABLE");
        openRequest();
    }
    if (!live()) return;
    // Keep the original 600 ms floor on fast links, allow for jitter
    // on slow ones, and retain the session's ten-second silence limit.
    for (auto& item:outstanding) if (item.size) {
        if (now-item.time<delay) continue;
        // A mode restart can span several seconds with a live connection.
        // Count actual retries rather than time spent outside update().
        if (item.attempts>=16) return fail("ACK TIMEOUT",true);
        if (!wire(item.data,item.size)) return fail("SEND FAILED",true);
        ++item.attempts;
        item.time=now;
    }
    flushOutbox();
    if (!live()) return;
    if (phase==Phase::Playing) {
        expireWrecks();
        if ((wasted || spectating || !controllable) && (targetPlayer!=65535 || targetActor!=65535))
            weaponTarget();
        else if (!wasted && !spectating) sendGear();
    }
    // CLocalPlayer::Process sends the balance and drunk level even when unchanged.
    if (phase==Phase::Playing && now-statsTime>1000) {
        uint8_t stats[9]={205};
        for (int i=0;i<4;i++) {
            stats[1+i]=uint8_t(money>>(8*i));
            stats[5+i]=uint8_t(drunk>>(8*i));
        }
        message(stats,sizeof stats*8,false);
        statsTime=now;
    }
    if (spectating && phase>=Phase::LoadingClass && phase<Phase::Playing)
        spectatorSync(preview.camera ? preview.eye : spawn);
    // CGameLogic::Update starts the wasted hold after PEDSTATE_DIE.
    // Bound the animation wait for missing clips, missing ground or headless peers.
    if (phase==Phase::Playing && wasted && !spectating) {
        const uint32_t age=deathAge();
        if (age>downAt+3000) {
            scene.removeAccessories(id);
            // CLocalPlayer::Process reuses an approved spawn until the
            // next class selection. Only a new selection needs RPC 129.
            if (spawnApproved && !forceClass) spawnPlayer();
            else {
                forceClass=wasted=false;
                preview={};
                request();
            }
        }
    }
    // Give queued gameplay RPCs the first slots released by ACKs.
    if (phase==Phase::Playing && subscribe && !usedOut && available() && !queuedCount) {
        projectiles=chat("/gtprojectiles");
        subscribe=false;
    }
    if (phase==Phase::Playing && !usedOut && available() && queuedCount) {
        uint8_t payload[133]{};
        const Rcon rcon(queued[0]);
        const bool console=rcon.command!=nullptr,command=queued[0][0]=='/';
        const char* text=console ? rcon.command : queued[0];
        unsigned n=strlen(text);
        // All lines fit in one byte. The upper bytes of both 32-bit
        // length fields are zero. Packet 201 omits the /rcon prefix.
        unsigned prefix=console ? 5 : command ? 4 : 1;
        if (console) payload[0]=201;
        payload[console ? 1 : 0]=uint8_t(n);
        memcpy(payload+prefix,text,n);
        if (rcon.password) memcpy(payload+prefix,"login",5);
        --queuedCount;
        if (queuedCount) memmove(queued,queued+1,queuedCount*sizeof queued[0]);
        memset(queued[queuedCount],0,sizeof queued[0]);
        if (console) message(payload,(n+prefix)*8,true);
        else rpc(command ? 50 : 101,payload,n+prefix);
    }
    if (phase!=Phase::Playing && queuedCount) {
        memset(queued,0,sizeof queued);
        queuedCount=0;
    }
    if (live() && phase >= Phase::Joining && now - ping >= 2000) {
        ping = now;
        uint8_t data[5] = {6};
        memcpy(data + 1, &now, 4);
        message(data, 40, false);
    }
}
} // namespace mp
