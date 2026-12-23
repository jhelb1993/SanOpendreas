#include "src/game/combat_rules.h"
#include <chrono>
#include "src/multiplayer/codepage.h"
#include "src/multiplayer/session.h"
#include "src/multiplayer/stream_profile.h"
#include "src/multiplayer/world_text.h"
#include "src/multiplayer/scoreboard.h"
#include "platform/pc/drive_aim.h"
#include "platform/pc/surf_pose.h"
#include "src/multiplayer/vehicle_follow.h"
#include "src/multiplayer/rcon.h"
#include "platform/pc/server_browser.h"
#include "build/mp/protocol.h"
#ifdef MP_LEGACY
#include "mp_short_rpc.h"
#endif
#include <initializer_list>
#include <cassert>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <unistd.h>
#include <arpa/inet.h>
#include <sys/socket.h>

namespace {
using namespace mp;
struct Fake final : Transport {
    bool opened = false, game = false;
    unsigned sends = 0;
    uint16_t expectedPort=7777;
    bool capture=false, footOnly=false;
    uint8_t reply[96]{};
    int n = 0;
    bool open(const char *ip, uint16_t port) override {
        assert(!opened && !strcmp(ip, "127.0.0.1") && port == expectedPort);
        return opened = true;
    }
    void close() override {
        assert(opened);
        opened = false;
    }
    bool send(const uint8_t *data, unsigned len) override {
        if (game) {
            assert(opened && len >= 4);
            if (capture && (!footOnly || len>69)) {
                assert(len<=sizeof reply);
                memcpy(reply,data,len);
                n=int(len);
            }
            ++sends;
            return true;
        }
        const uint8_t want[] = {'S', 'A', 'M', 'P', 127, 0, 0, 1, 97, 30, 'i'};
        assert(opened && len==sizeof want && !memcmp(data,want,10) && (data[10]=='i' || data[10]=='c' || data[10]=='r'));
        memcpy(reply, data, len);
        ++sends;
        return true;
    }
    int receive(uint8_t *data, unsigned cap) override {
        assert(opened && cap >= sizeof reply);
        memcpy(data, reply, sizeof reply);
        int result = n;
        n = 0;
        return result;
    }
};
void checks() {
    for (unsigned page : {1250u,1251u,1252u}) {
        text::page=page;
        for (unsigned i=0;i<256;++i) {
            unsigned cp=text::decode(i);
            assert(text::encode(cp)==(cp==0xfffd ? '?' : i));
        }
        assert(text::encode(0x1f600)=='?');
        assert(text::decode(0xa3)==(page==1250 ? 0x141u : page==1251 ? 0x408u : 0xa3u));
    }
    Endpoint host;
    for (auto name : {"127.1","x..org","-bad.org","abc-.org","x:123","test.org:65536","foo/bar.org"}) {
        strcpy(host.ip,name);
        assert(!host.splitPort());
    }
    strcpy(host.ip,"Play.Example.org:8123");
    assert(host.splitPort() && !strcmp(host.port,"8123"));
    Browser saved;
    saved.codepage=1251;
    host.ompEncryption=true;
    assert(saved.add(host)==0);
    saved.record(host);
    strcpy(saved.favorites[0].password,"test only");
    char path[]="/tmp/san-browser-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    close(fd);
    assert(saved.save(path,host));
    Browser restored;
    FILE* file=fopen(path,"r");
    assert(file);
    Endpoint loaded;
    restored.load(file,loaded);
    fclose(file);
    unlink(path);
    strcpy(host.ip,"play.example.org");
    assert(restored.find(host)==0 && restored.codepage==1251 && restored.recent==1);
    assert(loaded.ompEncryption && loaded.numeric("127.0.0.1").ompEncryption);
    assert(!strcmp(loaded.ip,"Play.Example.org") && !strcmp(restored.password,"test only"));
    ServerLookup lookup;
    strcpy(lookup.endpoint.ip,"localhost");
    Config result;
    assert(lookup.poll(0,result)==1 && !strcmp(result.ip,"127.0.0.1"));
    assert(lookup.poll(8000,result)==-1);
    restored.loadPassword(result);
    assert(!*restored.password);
    Browser browser;
    Config address;
    assert(browser.add(address)==0 && browser.add(address)==0 && browser.count==1);
    strcpy(browser.favorites[0].password,"Example 42!");
    strcpy(address.port,"7778");
    browser.loadPassword(address);
    assert(!*browser.password && browser.add(address)==1);
    strcpy(address.port,"7777");
    browser.loadPassword(address);
    assert(!strcmp(browser.password,"Example 42!"));
    browser.remove(0);
    browser.loadPassword(address);
    assert(!*browser.password && browser.count==1);
    Fake socket;
    Client client(socket);
    Config c;
    assert(c.valid());
    for (auto ip : {"127.1", "127.0.0.256", "127.0.0.1.", "01.2.3.4", "0.0.0.0", "224.0.0.1"}) {
        strcpy(c.ip, ip);
        assert(!c.valid());
    }
    c = {};
    strcpy(c.port, "65536");
    client.connect(c, 0);
    assert(client.status() == State::Invalid && !socket.opened);
    c = {};
    strcpy(c.nick,"[Clan]A.$=()@_9");
    assert(c.valid());
    strcpy(c.nick,"bad/name");
    assert(!c.valid());
    strcpy(c.nick, "bad name");
    assert(!c.valid());
    c = {};
    uint32_t start = UINT32_MAX - 300;
    client.connect(c, start);
    for (unsigned i = 1; i <= 3; i++)
        client.update(start + 1000 * i);
    assert(socket.sends == 3 && client.status() == State::Timeout && !socket.opened);
    client.connect(c, 0);
    const uint8_t info[] = {1, 2, 0, 50, 0,   3,   0, 0, 0, 'A', 'B', 'C',
                            2, 0, 0, 0,  'R', 'P', 2, 0, 0, 0,   'E', 'N'};
    memcpy(socket.reply + 11, info, sizeof info);
    for (int n = 1; n < int(11 + sizeof info); n++) {
        socket.n = n;
        client.update(1);
        assert(client.status() == State::Waiting);
    }
    socket.n = 11 + sizeof info;
    socket.reply[19] = 255;
    client.update(2);
    assert(client.status() == State::Waiting);
    socket.reply[19] = 0;
    socket.n = 11 + sizeof info;
    client.update(3);
    assert(client.status() == State::Online && client.info().players == 2 && client.info().capacity == 50 &&
           client.info().password && !strcmp(client.info().name, "ABC") &&
           !strcmp(client.info().mode, "RP"));
    assert(client.info().replyMs==3);
    client.requestPlayers(4);
    const uint8_t list[]={1,0,3,'A','B','C',0xfe,0xff,0xff,0xff};
    memcpy(socket.reply+11,list,sizeof list);
    socket.n=10+sizeof list;
    client.update(5);
    assert(client.playerStatus()==State::Waiting && !client.count);
    socket.n=11+sizeof list;
    client.update(6);
    assert(client.count==1 && !strcmp(client.players[0].name,"ABC") && client.players[0].score==-2);
    client.requestPlayers(10);
    for (unsigned i=1;i<=3;i++) client.update(10+1000*i);
    assert(client.playerStatus()==State::Timeout && client.status()==State::Online);
    client.update(5003);
    assert(socket.sends==9);
    client.requestVersion(5004);
    client.requestVersion(5005);
    assert(socket.sends==10 && socket.reply[10]=='r');
    const char rules[]="\003\000\017allowed_clients\0150.3.7, 0.3.DL\007artwork\003Yes\007version\0050.3.7";
    static_assert(10+sizeof rules<=sizeof socket.reply);
    memcpy(socket.reply+11,rules,sizeof rules-1);
    for (int i=0;i<int(sizeof rules)-1;++i) {
        socket.n=11+i;
        client.update(5006);
        assert(!*client.serverVersion() && client.allowedClients()==AllowedClients::Unknown &&
               client.serverArtwork()==Artwork::Unknown);
    }
    socket.n=10+sizeof rules;
    client.update(5007);
    assert(!strcmp(client.serverVersion(),"0.3.7") && client.allowedClients()==AllowedClients::Both &&
           client.serverArtwork()==Artwork::On);
    client.disconnect();
    assert(!*client.serverVersion() && client.allowedClients()==AllowedClients::Unknown &&
           client.serverArtwork()==Artwork::Unknown);
    auto checkRules=[&](const auto& data,AllowedClients allowed,Artwork artwork) {
        static_assert(10+sizeof data<=sizeof socket.reply);
        client.connect(c,0);
        memcpy(socket.reply+11,info,sizeof info);
        socket.n=11+sizeof info;
        client.update(1);
        client.requestVersion(2);
        memcpy(socket.reply+11,data,sizeof data-1);
        socket.n=10+sizeof data;
        client.update(3);
        assert(client.allowedClients()==allowed && client.serverArtwork()==artwork);
        assert(client.status()==State::Online && !c.dl && !c.publicDL);
        client.disconnect();
    };
    checkRules("\002\000\017allowed_clients\0050.3.7\007artwork\002No",AllowedClients::Classic,Artwork::Off);
    checkRules("\002\000\017allowed_clients\0060.3.DL\007artwork\003Yes",AllowedClients::DL,Artwork::On);
    checkRules("\002\000\017allowed_clients\0070.3.DL\000\007artwork\004Yes!",
               AllowedClients::Unknown,Artwork::Unknown);
    checkRules("\004\000\017allowed_clients\0060.3.DL\017allowed_clients\0050.3.7\007artwork\003Yes\007artwork\002No",
               AllowedClients::Unknown,Artwork::Unknown);
    client.disconnect();
    assert(!socket.opened && !client.active() && !client.info().name[0]);
}
// Captured layout of short legacy RPC frames, with synthetic payloads.
void spawnChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    const uint8_t interior[]={0,0,50,32,20,156,248,3};
    const auto initial=io.sends;
    g.datagram(interior,sizeof interior-1);
    assert(!g.world.interior && io.sends==initial);
    g.datagram(interior,sizeof interior);
    assert(g.world.interior==3 && io.sends==initial+1);
    g.datagram(interior,sizeof interior);
    assert(io.sends==initial+1);
    // Four-byte little-endian RPC payloads in legacy frames. The server
    // may release spectating alone or pair it with SpawnPlayer.
    uint8_t release[]={0,0,50,60,20,124,226,0,0,0,0,0};
    uint8_t force[]={0,0,50,60,20,129,226,0,32,0,0,0};
    g.spectating=true;
    auto sent=io.sends;
    g.datagram(release,sizeof release);
    g.datagram(force,sizeof force);
    g.update(1);
    assert(!g.spectating && g.respawned && io.sends==sent+1);
    g.spectating=true;
    g.respawned=false;
    g.datagram(release,sizeof release);
    g.update(2);
    assert(!g.spectating && g.respawned && io.sends==sent+2);
    g.respawned=false;
    g.datagram(force,sizeof force);
    assert(g.respawned && io.sends==sent+3);
    g.leave();
#endif
}
static void spaceChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    Config cfg;
    cfg.dl=true;
    g.join(cfg,0);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    static unsigned resets;
    resets=0;
    g.spaceChanged=[] { ++resets; };
    auto& pickup=g.pickups[0];
    pickup.id=11; pickup.type=2;
    pickup.pending=pickup.inside=true;
    g.shots[0].dirty=g.contact.valid=true;
    g.blastCount=1;
    g.scene.dirty=false;
    g.cashDrops[0]={0,0,0,25,0,0};
    const uint8_t area[]={3,4};
    send(156,area,2);
    assert(!resets && g.contact.valid);
    send(156,area,1);
    assert(resets==1 && !g.shots[0].dirty && !g.blastCount && !g.contact.valid);
    assert(!pickup.pending && !pickup.inside && pickup.fresh && pickup.id==11);
    assert(g.scene.dirty);
    g.contact.valid=true;
    send(156,area,1);
    assert(resets==1 && g.contact.valid);
    int32_t world=12345;
    send(48,&world,4);
    assert(resets==2 && g.downloads.world==world && g.world.interior==3 && !g.contact.valid);
    send(48,&world,4);
    assert(resets==2);
    world=0;
    send(156,&world,1);
    g.collect(0,0,0,false);
    assert(!g.money && g.cashDrops[0].amount==25);
    send(48,&world,4);
    g.collect(0,0,0,false);
    assert(g.money==25 && !g.cashDrops[0].amount && resets==4);
    g.leave();
    g.join({},0);
    g.phase=Phase::Playing;
    world=1;
    send(48,&world,4);
    assert(!g.downloads.world && resets==4);
    g.leave();
    puts("Interior and DL world separation, duplicate changes and contact reset OK");
#endif
}

static void outboundChecks() {
#ifdef MP_LEGACY
    struct Link final : Transport {
        unsigned count{};
        uint8_t codes[1024]{};
        bool active{};
        bool open(const char*,uint16_t) override { return active=true; }
        void close() override { active=false; }
        int receive(uint8_t*,unsigned) override { return 0; }
        bool send(const uint8_t* data,unsigned n) override {
            assert(active);
            // The short RPCs below all have four header bytes.
            if (n>6 && data[5]==encodeByte[20]) {
                assert(count<sizeof codes);
                codes[count++]=data[6]^uint8_t(7777^0xcc);
            }
            return true;
        }
    } link;
    Session g(link);
    auto join=[&] {
        g.join({},0);
        g.phase=Phase::Playing;
        link.count=0;
    };
    auto ack=[&](unsigned lo,unsigned hi) {
        const uint8_t range[]={0xe2,uint8_t(lo),uint8_t(lo>>8),uint8_t(hi),uint8_t(hi>>8)};
        g.datagram(range,sizeof range);
    };
    join();
    uint8_t approval[]={1,0,0,0};
    g.phase=Phase::Spawning;
    shortRpc(g)(129,approval,4);
    ack(0,65535);
    link.count=0;
    for (int i=0;i<100;i++) g.clickMap(i,1,1);
    assert(g.live() && link.count==17);
    g.update(100);
    auto sent=g.traffic.sent;
    g.onFoot(1,2,3,0,0);
    assert(g.traffic.sent>sent); // Movement bypasses the reliable backlog.
    g.impact(g.id,g.id,54,100);
    assert(g.dead() && g.live() && link.count==17);
    ack(4,8);
    g.update(110);
    assert(link.count==22);
    ack(4,8);
    g.update(120);
    assert(link.count==22);
    // Drain several windows, including the gap occupied by foot sync.
    for (unsigned i=0;i<6;i++) {
        ack(0,65535);
        g.update(130+i);
    }
    assert(link.count==102);
    for (int i=0;i<100;i++) assert(link.codes[i]==encodeByte[119]);
    assert(link.codes[100]==encodeByte[115] && link.codes[101]==encodeByte[53]);
    ack(0,65535);
    g.update(600);
    g.deathSettled();
    g.update(3100);
    g.deathSettled();
    assert(g.dead() && link.count==102);
    g.update(3601);
    assert(!g.dead() && link.count==103 && link.codes[102]==encodeByte[52]);
    g.changeClassOnDeath();
    assert(g.choosingClass());
    g.impact(g.id,g.id,54,100);
    g.update(9102); // no animation callback on a headless client
    assert(g.phase==Phase::LoadingClass && link.codes[link.count-1]==encodeByte[128]);
    shortRpc(g)(129,approval,4);
    assert(g.phase==Phase::LoadingClass); // stale spawn permission

    join();
    g.clickMap(1,1,1);
    g.update(500);
    ack(0,0);
    g.clickMap(2,1,1);
    g.update(1100);
    assert(link.count==2); // 500 ms RTT plus variation postpones retry.
    g.update(2000);
    assert(link.count==3);
    ack(1,1);
    g.update(4000);
    assert(link.count==3);

    join();
    for (int i=0;i<100;i++) g.clickMap(i,1,1);
    g.update(600);
    assert(link.count==34);
    join();
    g.update(800);
    assert(!link.count);
    // A peer that never acknowledges cannot grow the queue indefinitely.
    for (int i=0;i<1000 && g.live();i++) g.clickMap(i,1,1);
    assert(g.phase==Phase::Failed && link.count==17 && !link.active);
    g.service(900,"");
    assert(g.phase==Phase::Retry);
    g.leave();
    puts("Reliable bursts, duplicate ACKs, movement, damage/death/spawn, adaptive retries and overflow recovery OK");
#endif
}
static void recoveryChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    auto send=shortRpc(g);
    g.join({},100);
    g.phase=Phase::Joining;
    {
        // Full unaligned InitGame including 212 model bytes and trailing flag.
        uint8_t packet[300]{};
        unsigned bit=0;
        auto bits=[&](unsigned value,int width) {
            while (width--) {
                packet[bit/8]|=((value>>width)&1)<<(7-bit%8);
                ++bit;
            }
        };
        auto word=[&](unsigned v) { bits(v,8); bits(v>>8,8); };
        auto dword=[&](unsigned v) { word(v); word(v>>16); };
        constexpr unsigned payload=403+3*8+212*8+32;
        bits(0,1); word(0); bits(6,4); bits(0,1); bits(0,1);
        word(16+19+payload);
        bit=(bit+7)&~7u;
        bits(20,8); bits(139,8); bits(6,3); word(payload);
        unsigned start=bit;
        bits(0x90,8);
        bit=start+72; dword(3); word(9);
        bit=start+201; bits(1,1); dword(321); bits(1,1);
        dword(30); dword(60); dword(0); dword(2); dword(2);
        bits(3,8); bits('T',8); bits('s',8); bits('t',8);
        for (int i=0;i<212;i++) bits(i,8);
        dword(1);
        assert(bit==start+payload);
        g.datagram(packet,(bit+7)/8);
        const auto& init=g.settings;
        assert(g.phase==Phase::LoadingClass && g.id==9 && g.classes==3);
        assert(init.zones && !init.interiorWeapons && init.localChat && init.lan && init.instagib);
        assert(g.sendInterval(true)==15 && g.sendInterval(false)==15);
        assert(init.footMs==30 && init.carMs==60 && init.aimMs==50 && init.deathDrop==321);
        assert(init.multiplier==2 && init.lagComp==2 && init.models[211]==211 && g.vehicleFriendlyFire);
        assert(!strcmp(g.serverName,"Tst"));
        uint8_t selection[23]={1,255,55,1};
        send(128,selection,sizeof selection);
        assert(g.phase==Phase::Selecting && g.spawn.skin==311);
        g.select(1);
        selection[2]=74; selection[3]=0;
        send(128,selection,sizeof selection);
        assert(g.phase==Phase::Selecting && g.spawn.skin==0);
        uint8_t outfit[8]={9,0,0,0,44,1};
        send(153,outfit,8);
        assert(g.spawn.skin==300);
        outfit[4]=56;
        send(153,outfit,8);
        assert(g.spawn.skin==300);
    }
    g.join({},100);
    assert(g.settings.footMs==50 && !g.settings.models[211]);
    g.phase=Phase::Playing;
    uint8_t cmd[]={3,0,0,0,'/','o','k'};
    auto beforeLines=g.lines;
    auto writes=io.sends;
    send(50,cmd,6);
    assert(g.lines==beforeLines);
    send(50,cmd,sizeof cmd);
    assert(g.lines==beforeLines+1 && io.sends==writes && !strcmp(g.history[beforeLines%Session::History].text,"Server: /ok"));
    float xyz[]={2495,-1663,55};
    send(13,xyz,12);
    assert(g.findZ && g.moved && g.spawn.z==55);
    send(12,xyz,12);
    assert(!g.findZ && g.spawn.z==55);
    uint8_t shop[32]="FDCHICK";
    g.interfaceRpc(33,shop,32);
    assert(g.shopChanged && !strcmp(g.shopName,"FDCHICK"));
    shop[0]=0;
    g.interfaceRpc(33,shop,31);
    assert(*g.shopName);
    g.interfaceRpc(33,shop,32);
    assert(!*g.shopName);
    unsigned before=io.sends;
    g.clickMap(NAN,0,0);
    g.clickMap(3001,0,0);
    assert(io.sends==before);
    g.clickMap(1000,-500,0);
    assert(io.sends==before+1);
    const uint8_t tick[]={0xe8,3,0,0xc0};
    send(60,tick,4);
    assert(g.timerSynced && g.serverTime(100)==1000);
    const uint8_t night[]={23,58},morning[]={6},run[]={1},stop[]={0},rain[]={8},dry[]={1};
    send(29,night,2);
    send(94,morning,1);
    assert(g.world.hour==6 && g.world.minute==58);
    const uint8_t invalid[]={24,60};
    send(29,invalid,2);
    send(29,night,1);
    send(94,invalid,1);
    send(152,rain,1);
    send(30,run,1);
    send(152,dry,1);
    assert(g.world.ticking && g.world.immediateWeather==8 && g.world.weather==1);
    send(60,invalid,2);
    const uint8_t otherTick[]={3,2,1,0};
    send(60,otherTick,4);
    send(94,night,1);
    assert(g.world.hour==6 && g.world.minute==58);
    send(29,night,2);
    assert(g.world.hour==23 && g.world.minute==58);
    send(30,stop,1);
    assert(!g.world.ticking);
    assert(g.serverTime(120)==1020);
    send(60,tick,3);
    assert(g.serverTime(120)==1020);
    send(251,tick,4);
    send(251,tick,4);
    const uint8_t packet[]={0,0,50,16,252,0};
    g.datagram(packet,sizeof packet);
    assert(g.unknownRpcs==2 && g.unknownPackets==1);
    const uint8_t player[]={8,0,255,0,0,0,0,3,'A','n','n'};
    send(137,player,sizeof player);
    g.dialog.id=12;
    g.checkpoints[0].id=2;
    g.world.wanted=4;
    g.index=1;
    g.riding=42;
    auto sent=io.sends;
    send(40,tick,1);
    assert(g.phase==Phase::Playing);
    send(40,nullptr,0);
    assert(g.restarting && g.phase==Phase::Joining && io.opened && io.sends==sent);
    assert(!g.riding && !g.world.wanted && !g.index && g.dialog.id<0 && g.checkpoints[0].id<0);
    assert(!strcmp(g.nickname(8),"Ann") && g.serverTime(130)==1030);
    const uint8_t keepAlive[]={0,0,50,16,23,0};
    g.update(6100);
    g.datagram(keepAlive,sizeof keepAlive);
    g.update(12100);
    assert(g.restarting && g.phase==Phase::Joining && g.unknownPackets==1);
    uint8_t init[15]={};
    init[9]=2;
    sent=io.sends; // Exclude keepalive traffic.
    send(139,init,sizeof init);
    assert(g.phase==Phase::LoadingClass && g.classes==2 && !g.restarting && io.sends==sent+1);
    g.phase=Phase::Playing;
    g.service(22200,"");
    assert(!io.opened && g.phase==Phase::Retry && !g.unknownRpcs && !g.unknownPackets);
    unsigned t=22200;
    for (unsigned i=1;i<=3;i++) {
        assert(g.retries==i);
        t+=2000u<<(i-1);
        g.service(t-1,"");
        assert(!io.opened);
        g.service(t,"");
        assert(io.opened && g.phase==Phase::Opening);
        t+=10001;
        g.service(t,"");
    }
    assert(!io.opened && g.phase==Phase::Failed);
    g.join({},0);
    g.phase=Phase::Playing;
    g.service(10001,"");
    g.leave();
    g.service(15000,"");
    assert(g.phase==Phase::Idle && !io.opened);
    for (int reason:{32,36,37}) {
        g.join({},0);
        g.phase=Phase::Playing;
        uint8_t end[]={0,0,50,16,uint8_t(reason),0};
        g.datagram(end,sizeof end);
        g.service(10,"");
        assert(!io.opened && g.phase==Phase::Failed);
    }
    g.join({},0);
    g.phase=Phase::Playing;
    g.world.wanted=6;
    g.dialog.id=12;
    g.service(10001,"");
    Config next;
    io.expectedPort=7778;
    strcpy(next.port,"7778");
    g.join(next,10002);
    g.service(12002,"");
    assert(g.phase==Phase::Opening && !g.retries && !g.world.wanted && g.dialog.id<0);
    g.leave();
    puts("Restart, clock sync, unhandled IDs, retry limits, cancellation and server change OK");
#endif
}
static void spawnFlowChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    auto send=shortRpc(g);
    g.phase=Phase::LoadingClass;
    g.classes=2;
    uint8_t info[22]={4,23};
    float pos[]={2497,-1664,13,90};
    memcpy(info+6,pos,sizeof pos);
    send(68,info,sizeof info);
    const uint8_t deny[4]={},yes[4]={1},force[4]={2},bad[4]={1,1};
    send(128,deny,1);
    assert(g.phase==Phase::ClassDenied && io.opened);
    g.accept();
    assert(g.phase==Phase::LoadingClass);
    send(128,deny,1);
    g.select(-1);
    assert(g.index==1 && g.phase==Phase::LoadingClass);
    send(128,deny,1);
    send(129,yes,4);
    assert(g.phase==Phase::ClassDenied);
    send(129,force,4);
    assert(g.phase==Phase::Playing && g.spawn.skin==23 && g.team==4 && g.spawn.x==2497);
    g.phase=Phase::Selecting;
    g.accept();
    send(129,bad,4);
    assert(g.phase==Phase::Spawning);
    send(129,deny,4);
    assert(g.phase==Phase::Selecting);
    g.accept();
    send(124,yes,4);
    send(129,yes,4);
    assert(g.spectating && g.phase==Phase::Selecting);
    g.select(-1);
    assert(g.phase==Phase::Selecting && g.index==1);
    send(129,force,4);
    assert(!g.spectating && g.phase==Phase::Playing);
    g.leave();
    // Spectating must not issue an automatic secondary attack or respawn.
    g.join({},0);
    g.phase=Phase::Playing;
    const uint8_t deathMessage[]={7,0,3,0,22},environment[]={255,255,3,0,54};
    send(55,deathMessage,4);
    assert(!*g.deaths[4].victim);
    const uint8_t joinedKiller[]={7,0,0,0,0,0,0,6,'K','i','l','l','e','r'};
    send(137,joinedKiller,sizeof joinedKiller);
    g.scores[7].rgb=0x338866;
    send(55,deathMessage,5);
    send(55,environment,5);
    send(138,joinedKiller,2);
    g.scores[7].rgb=0xffffff;
    assert(!*g.deaths[4].killer && g.deaths[4].weapon==54 && *g.deaths[4].victim);
    assert(!strcmp(g.deaths[3].killer,"Killer") && g.deaths[3].killerRGB==0x338866 && g.deaths[3].weapon==22);
    for (int i=0;i<4;i++) send(55,deathMessage,5);
    assert(g.deaths[0].weapon==54 && g.deaths[4].weapon==22);
    g.drunk=200;
    g.action.special=5;
    send(14,deny,4);
    assert(g.dead() && !g.drunk && !g.action.special);
    send(124,yes,4);
    io.capture=true;
    g.update(6000);
    assert(g.spectating && g.dead());
    assert(io.n!=24 || io.reply[5]!=encodeByte[212]);
    g.spectatorSync(g.spawn,16);
    assert(io.n==24 && io.reply[5]==encodeByte[212]);
    io.capture=false;
    io.n=0;
    send(74,nullptr,0);
    send(124,deny,4);
    assert(!g.spectating && !g.dead() && g.phase==Phase::LoadingClass);
    g.leave();
    for (auto phase : {Phase::LoadingClass,Phase::Spawning}) {
        g.join({},0);
        g.phase=phase;
        g.dialog.id=70;
        g.update(8000);
        send(15,yes,1);
        g.update(15000);
        assert(g.phase==phase);
        // A pending dialog never masks a silent connection.
        g.update(19000);
        assert(g.phase==Phase::Failed && !io.opened);
        g.leave();
    }
    puts("Class rejection, manual retry, server spawn, spectator takeover and login timeouts OK");
#endif
}
static void dialogChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Selecting;
    auto& d=g.dialog;
    d.id=90; d.style=5; d.rows=3;
    strcpy(d.body,"Name\tJob\nOne\tTaxi\nTwo\tMedic\nThree\tPolice");
    g.navigate(-1);
    assert(d.row==2);
    uint8_t label[67]={7};
    label[34]=1;
    uint8_t select[5]={128};
    assert(g.interfaceRpc(83,select,sizeof select));
    assert(g.interfaceRpc(134,label,sizeof label));
    assert(d.row==2 && g.focus>=0 && g.labels[g.focus].id==7);
    const auto initial=io.sends;
    g.respond(true,"");
    assert(d.id<0 && io.sends==initial+1);
    g.respond(true,"");
    assert(io.sends==initial+2);
    d.id=91; d.style=3;
    const auto revision=g.dialogRevision;
    uint8_t truncated[]={3,0,1,20,0,0},hide[]={255,255};
    assert(g.interfaceRpc(61,truncated,sizeof truncated));
    assert(d.id==91 && g.dialogRevision==revision);
    assert(g.interfaceRpc(61,hide,sizeof hide));
    assert(d.id<0 && g.dialogRevision!=revision && io.sends==initial+2);
    g.leave();
    puts("Pre-spawn dialog, overlapping TextDraw selection and server cancellation OK");
#endif
}
static void legacyMenuChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    const uint8_t id=127,other=1;
    uint8_t data[101+33+12*32]={id};
    memset(data+5,'A',32); // Non-terminated title at maximum wire size.
    data[49]=1;
    data[53+4*11]=1;
    data[133]=12;
    memcpy(data+134+11*32,"Last",4);
    auto send=[&](uint8_t code,const uint8_t* bytes,unsigned n) {
        assert(g.interfaceRpc(code,bytes,n));
    };
    send(77,&id,1);
    assert(!g.menu());
    for (unsigned n=0;n<sizeof data;n++) send(76,data,n);
    send(77,&id,1);
    assert(!g.menu());
    send(76,data,sizeof data);
    send(77,&id,1);
    assert(g.menu() && strlen(g.menu()->title)==32 && g.menuRow==11);
    assert(!strcmp(g.menu()->cell[0][11],"Last"));
    data[133]=13;
    send(76,data,sizeof data);
    send(78,&other,1);
    g.navigate(1);
    assert(g.menuRow==11 && g.menu()->rows==12);
    const unsigned initial=io.sends;
    send(78,&id,1);
    assert(!g.menu() && io.sends==initial);
    data[133]=12;
    data[49]=0;
    send(76,data,sizeof data);
    send(77,&id,1);
    g.navigate(-1);
    g.respond(true,"");
    assert(g.menu() && g.menuRow==-1 && io.sends==initial);
    g.respond(false,"");
    g.respond(false,"");
    assert(!g.menu() && io.sends==initial+1);
    shortRpc(g)(40,nullptr,0);
    send(77,&id,1);
    assert(!g.menu());
    g.phase=Phase::Playing;
    g.id=4;
    auto rpc=shortRpc(g);
    uint8_t join[]={3,0,0,0,0,0,0,3,'Z','e','d'};
    rpc(137,join,sizeof join,1);
    join[0]=2; join[6]=1;
    rpc(137,join,sizeof join,2);
    ScoreList list;
    list.refresh(g,ScoreList::Default);
    assert(list.count==2 && list.ids[0]==4 && list.ids[1]==3);
    unsigned sent=io.sends;
    g.clickPlayer(2);
    g.clickPlayer(1000);
    assert(io.sends==sent);
    list.refresh(g,ScoreList::Name);
    assert(!list.click(g,1,1));
    uint8_t rename[]={3,0,3,'A','c','e',1};
    rpc(11,rename,sizeof rename,3);
    list.refresh(g,ScoreList::Name);
    assert(list.selected==0 && list.ids[0]==3);
    assert(!list.click(g,1,2)); // Another ID moved under the pointer.
    uint8_t points[]={3,0,255,255,255,255,0,0,0,0};
    rpc(155,points,sizeof points,4);
    list.refresh(g,ScoreList::Points);
    assert(list.ids[0]==4 && list.ids[1]==3);
    assert(!list.click(g,1,1));
    rpc(138,rename,2,5);
    join[0]=3; join[6]=0;
    rpc(137,join,sizeof join,6);
    list.refresh(g,ScoreList::Points);
    assert(!list.confirmed && !list.click(g,1,2));
    assert(!list.click(g,1,1) && list.click(g,1,2));
    rename[6]=2; // Only the exact success flag may commit a rename.
    rpc(11,rename,sizeof rename,7);
    assert(!strcmp(g.nickname(3),"Zed"));
    const uint8_t debt[]={0xb5,0xff,0xff,0xff};
    rpc(18,debt,sizeof debt,8);
    assert(int32_t(g.money)==-75);
    rpc(20,nullptr,0,9);
    assert(!g.money);
    g.requestScores();
    g.update(3000);
    sent=io.sends;
    g.requestScores();
    assert(io.sends==sent);
    g.update(3001);
    sent=io.sends;
    g.requestScores();
    assert(io.sends==sent+1);
    puts("Scoreboard NPC exclusion, signed sorting, rename, reused IDs, wallet and 3s throttle OK");
    g.leave();
    puts("Legacy menu cache, invalid replacements, blocked rows, server hide and exit OK");
#endif
}
static void reportChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},10);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    uint8_t peer[28]={7};
    send(32,peer,28);
    auto* remote=g.findRemote(7);
    assert(remote);
    assert(g.sendInterval(false)==g.settings.footMs+1);
    assert(g.sendInterval(true)==g.settings.carMs+1);
    remote->weapon=22;
    remote->car=1;
    remote->seat=2;
    remote->surf.object=50;
    remote->action.special=5;
    remote->attacking=remote->aiming=remote->fired=true;
    remote->travel[0]=remote->speed=4;
    g.settings.deathDrop=75;
    send(95,peer,24);
    send(166,peer,2);
    send(166,peer,2);
    assert(!remote->car && !remote->seat && !remote->surf.object && !remote->action.special);
    assert(!remote->attacking && !remote->aiming && !remote->fired && !remote->travel[0] && !remote->speed);
    assert(g.cashDrops[0].amount==75 && !g.cashDrops[1].amount);
    unsigned balance=g.money;
    g.collect(0,0,0,false);
    assert(g.money==balance+75 && !g.cashDrops[0].amount);
    g.settings.deathDrop=0;
    assert(g.pickups[1].id<0);
    remote->health=100;
    send(166,peer,1);
    assert(g.pickups[1].droppedBy==7 && g.pickups[1].model==346);
    send(97,peer,2);
    assert(g.pickups[1].id>=0);
    send(97,peer,1);
    assert(g.pickups[0].id==7 && g.pickups[1].id<0);
    uint8_t report[30]={7,0,1,0,0,0,155,1,0,0,4,0,0,0,3};
    g.interfaceRpc(112,report,29);
    assert(!g.reportCount);
    g.interfaceRpc(112,report,30);
    assert(g.reportCount==1 && g.reports[0].model==411 && g.reports[0].colour==4);
    report[14]=255;
    g.interfaceRpc(112,report,30);
    assert(g.reportCount==1);
    uint8_t stats[200]{};
    stats[28*4]=12;
    stats[35*4]=91;
    g.interfaceRpc(102,stats,195);
    assert(!g.serverStats.valid);
    g.interfaceRpc(102,stats,196);
    assert(g.serverStats.sent==12 && g.serverStats.received==91);
    stats[28*4]=5;
    g.interfaceRpc(102,stats,200);
    assert(g.serverStats.sent==5 && g.traffic.received>0);
    uint8_t car[28]={1,0,155,1};
    send(164,car,28);
    auto* v=g.vehicle(1);
    assert(v);
    uint8_t plate[]={1,0,2,'A','B'};
    send(123,plate,5);
    assert(!strcmp(v->plate,"AB"));
    send(123,plate,4);
    assert(!strcmp(v->plate,"AB"));
    plate[2]=0;
    send(123,plate,3);
    assert(!v->plate[0]);
    g.leave();
    assert(!g.serverStats.valid && !g.reportCount);
    puts("Weapon drop ownership, plate changes, crime reports and legacy statistics OK");
#endif
}
#ifdef MP_LEGACY
static void pressureChecks() {
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=0;
    const auto baseline=mem::tagBytes(mem::TAG_WORLD);
    auto send=shortRpc(g);
    auto id=[](uint8_t* p,unsigned n) { p[0]=uint8_t(n); p[1]=uint8_t(n>>8); };
    uint8_t peer[28]{},car[28]={0,0,155,1},crate[40]={0,0,200,4};
    memset(crate+35,255,4);
    // Separate the first wave from the player, car and object arriving last.
    auto place=[&](uint8_t* p,unsigned n,unsigned active,unsigned offset) {
        id(p,n);
        float x=n<=active ? 0.f : 1000.f;
        memcpy(p+offset,&x,4);
    };
    for (unsigned i=1;i<=200;i++) { place(peer,i,g.MaxRemote,7); send(32,peer,28); }
    for (unsigned i=1;i<=700;i++) { place(car,i,g.MaxCars,6); send(164,car,28); }
    for (unsigned i=1;i<=2000;i++) {
        place(crate,i,Scene::Capacity,6);
        assert(g.scene.rpc(44,crate,40,0));
    }
    // RPC 113 has a presence bit before the model, bone and transforms.
    uint8_t item[59]{},body[52]={200,4,0,0,6};
    item[6]=128;
    for (unsigned i=0;i<sizeof body;i++) {
        item[6+i]|=body[i]>>1;
        item[7+i]=uint8_t(body[i]<<7);
    }
    for (unsigned i=1;i<=200;i++) for (int k=0;k<10;k++) {
        id(item,i); item[2]=k;
        assert(g.scene.rpc(113,item,sizeof item,0));
    }
    const auto full=mem::tagBytes(mem::TAG_WORLD);
    auto check=[&] {
        const auto c=g.streamCounts();
        assert(c.players==g.MaxRemote && c.players+c.queuedPlayers==200);
        assert(c.vehicles==g.MaxCars && c.vehicles+c.queuedVehicles==700);
        assert(c.objects==Scene::Capacity && c.objects+c.queuedObjects==4000);
        for (auto& r:g.peers) assert(g.findRemote(r.id)==&r);
        for (auto& v:g.cars) assert(g.vehicle(v.id)==&v);
        for (auto& o:g.scene.objects) assert(g.scene.findSlot(o.id)==&o-g.scene.objects);
    };
    check();
    char path[]="/tmp/san-stream-XXXXXX";
    int fd=mkstemp(path);
    assert(fd>=0);
    close(fd);
    StreamProfile profile;
    profile.sample(g,path,1);
    double total=0;
    for (unsigned tick=1;tick<=50;tick++) {
        g.update(100*tick);
        const bool far=((tick-1)/5)%2==0;
        g.watch.rpc=126;
        g.watch.target=far ? 200 : 1;
        const auto start=std::chrono::steady_clock::now();
        g.prioritize({far ? 1000.f : 0.f,0,0});
        total+=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count();
        assert(g.findRemote(g.watch.target));
        if (tick==1) assert(g.vehicle(g.MaxCars+1) && g.scene.findSlot(Scene::Capacity+1)>=0);
        check();
        profile.sample(g,path,100000);
    }
    FILE* log=fopen(path,"r");
    char line[256];
    assert(log && fgets(line,sizeof line,log) && strstr(line,"queued_objects"));
    assert(fgets(line,sizeof line,log) && !strncmp(line,"50,100000,100000,",17));
    assert(!fgets(line,sizeof line,log));
    fclose(log);
    unlink(path);
    // Leave a single queued item alongside the entire active scene.
    auto& q=g.scene.waiting;
    auto* survivor=&q.entries[q.order[0]];
    const int key=survivor->id;
    while (q.count>1) {
        int n=q.entries[q.order[q.count-1]].id;
        if (n>=65536) {
            id(item,(n-65536)/10); item[2]=(n-65536)%10; item[6]=0;
            assert(g.scene.rpc(113,item,7,0));
        } else {
            id(crate,n);
            assert(g.scene.rpc(47,crate,2,0));
        }
    }
    assert(q.find(key)==survivor);
    const auto reduced=mem::tagBytes(mem::TAG_WORLD);
    assert(full-reduced>3000*sizeof(Scene::Object));
    printf("Pressure 200/700/4000: %.1f us/rank, %u extra world bytes, %u reclaimed with one object queued\n",
           total/50,full-baseline,full-reduced);
    g.leave();
    assert(mem::tagBytes(mem::TAG_WORLD)==baseline);
}
static void crowdChecks() {
    for (int players : {50,100,200}) {
        Fake io;
        io.game=true;
        Session g(io);
        g.join({},0);
        g.phase=Phase::Playing;
        g.id=0;
        auto send=shortRpc(g);
        const auto initial=mem::tagBytes(mem::TAG_WORLD);
        auto setId=[](uint8_t* p,int id) { p[0]=uint8_t(id); p[1]=uint8_t(id>>8); };
        uint8_t peer[28]{},car[28]={0,0,155,1},crate[40]={0,0,200,4};
        memset(crate+35,255,4);
        const int cars=players*7/2,objects=players*5;
        for (int i=1;i<=players;i++) { setId(peer,i); send(32,peer,sizeof peer); }
        assert(g.sendInterval(false)==g.settings.footMs+players);
        for (int i=1;i<=cars;i++) { setId(car,i); send(164,car,sizeof car); }
        for (int i=1;i<=objects;i++) { setId(crate,i); assert(g.scene.rpc(44,crate,sizeof crate,0)); }
        uint8_t skin[8]{},life[6]{},pos[14]{};
        constexpr int rounds=200;
        auto start=std::chrono::steady_clock::now();
        for (int tick=1;tick<=rounds;tick++) {
            float value=float(tick);
            setId(skin+4,tick%2 ? 285 : 311);
            memcpy(life+2,&value,4);
            memcpy(pos+2,&value,4);
            for (int i=1;i<=players;i++) { setId(skin,i); send(153,skin,sizeof skin); }
            for (int i=1;i<=cars;i++) { setId(life,i); send(147,life,sizeof life); }
            for (int i=1;i<=objects;i++) { setId(pos,i); assert(g.scene.rpc(45,pos,sizeof pos,tick)); }
        }
        double us=std::chrono::duration<double,std::micro>(std::chrono::steady_clock::now()-start).count()/rounds;
        printf("Crowd %d/%d/%d: %.1f us/update sweep, %zu session bytes, %u extra world bytes\n",
               players,cars,objects,us,sizeof(g),mem::tagBytes(mem::TAG_WORLD)-initial);
        for (int i=1;i<=players;i++) {
            assert(g.findRemote(i) && g.findRemote(i)->to.skin==311);
            setId(peer,i); send(163,peer,2);
        }
        for (int i=1;i<=cars;i++) {
            assert(g.vehicle(i) && g.vehicle(i)->hp==rounds);
            setId(car,i); send(165,car,2);
        }
        for (int i=1;i<=objects;i++) {
            int slot=g.scene.findSlot(i);
            assert(slot>=0 && g.scene.objects[slot].pos[0]==rounds);
            setId(crate,i); assert(g.scene.rpc(47,crate,2,0));
        }
        assert(mem::tagBytes(mem::TAG_WORLD)==initial);
        g.leave();
    }
}
#endif
static void deferredChecks() {
    struct Item { int id=-1; };
    const auto initial=mem::tagBytes(mem::TAG_WORLD);
    // Empty the middle page while retaining the last partial page.
    Deferred<Item,101> sparse;
    for (int i=0;i<101;i++) assert(sparse.append(i));
    auto* stable=sparse.find(100);
    const auto high=mem::tagBytes(mem::TAG_WORLD);
    for (int i=32;i<64;i++) assert(sparse.erase(sparse.find(i)));
    assert(mem::tagBytes(mem::TAG_WORLD)==high-32*sizeof(Item));
    for (int i=32;i<64;i++) assert(sparse.append(i));
    assert(sparse.find(100)==stable && sparse.full());
    Item out{};
    for (int i=0;i<101;i++) {
        int expected=i<32 ? i : i<69 ? i+32 : i-37;
        assert(sparse.take(out) && out.id==expected);
    }
    assert(mem::tagBytes(mem::TAG_WORLD)==initial);
    Deferred<Item,64> queue;
    // All IDs collide, including synthetic player accessory IDs.
    for (int i=0;i<64;i++) assert(queue.append(65536+64*i));
    assert(queue.full() && !queue.find(1) && !queue.append(1));
    auto* middle=queue.find(65536+64*19);
    assert(middle && queue.erase(middle) && !queue.find(65536+64*19));
    assert(queue.append(200)==middle);
    Item live{201};
    queue.exchange(live,*middle);
    assert(live.id==200 && !queue.find(200) && queue.find(201)==middle);
    assert(!queue.erase(&live));
    for (int i=0;i<64;i++) if (i!=19)
        assert(queue.take(live) && live.id==65536+64*i);
    assert(queue.take(live) && live.id==201 && !queue.take(live));
    assert(mem::tagBytes(mem::TAG_WORLD)==initial);
    for (int i=0;i<40;i++) assert(queue.append(i));
    queue.reset();
    assert(!queue.find(39) && mem::tagBytes(mem::TAG_WORLD)==initial);
}
#ifdef MP_LEGACY
static auto longRpc(Session& g) {
    return [&g](unsigned code,const uint8_t* data,unsigned n) {
        assert(n>=32 && n<=65);
        uint8_t packet[80]={};
        unsigned bit=0;
        auto bits=[&](unsigned value,int width) {
            while (width--) {
                packet[bit/8]|=((value>>width)&1)<<(7-bit%8);
                ++bit;
            }
        };
        auto word=[&](unsigned v) { bits(v,8); bits(v>>8,8); };
        bits(0,1); word(0); bits(6,4); bits(0,1); bits(0,1);
        word(16+19+8*n);
        bit=(bit+7)&~7u;
        bits(20,8); bits(code,8); bits(6,3); word(8*n);
        for (unsigned i=0;i<n;i++) bits(data[i],8);
        g.datagram(packet,(bit+7)/8);
    };
}

static void dlRegistrationChecks() {
    Fake io;
    io.game=true;
    Session g(io);
    auto send=shortRpc(g);
    auto large=longRpc(g);
    Config cfg;
    for (bool dl:{false,true}) {
        cfg.dl=dl;
        g.join(cfg,0);
        g.phase=Phase::Playing;
        g.id=0;
        int amount=2;
        uint8_t object[40]={7,0,200,4};
        memset(object+35,255,4);
        large(44,object,sizeof object);
        const int index=g.scene.findSlot(7);
        assert(index>=0);
        g.scene.dirty=false;
        g.pickups[0].id=7;
        g.pickups[1].id=65536+7;
        send(64,object,2);
        send(125,nullptr,0);
        send(92,&amount,3);
        send(150,&amount,3);
        send(151,object,2);
        send(169,object,1);
        assert(!g.scene.dirty && !g.drunkStrength() && !g.steering.delay && g.pickups[1].id>0);
        send(92,&amount,4);
        send(150,&amount,4);
        send(151,object,1);
        uint8_t edit[]={0x83,0x80,0}; // Player object 7
        send(117,edit,sizeof edit);
        assert(g.editor.mode==117);
        send(169,object,2);
        assert(g.scene.dirty==dl && g.scene.objects[index].noCamera==dl);
        send(28,nullptr,0);
        assert(!g.editor.mode && g.scene.objects[index].noCamera==dl);
        assert(g.pickups[0].id==7 && (g.pickups[1].id<0)==dl);
        assert(g.drunkStrength()==(dl ? 2u : 0u) && g.steering.delay==(dl ? 2 : 0));
        if (!dl) { g.leave(); continue; }
        assert(!g.drunk && !g.steering.sample(99));
        send(150,&amount,4);
        assert(!g.steering.sample(-40) && g.steering.sample(0)==99);
        amount=6000;
        send(92,&amount,4);
        assert(g.drunkStrength()==255 && !g.drunk);
        send(35,&amount,4);
        assert(g.drunkStrength()==120 && g.drunk==6000);
        amount=-1;
        send(150,&amount,4);
        assert(g.steering.sample(15)==15);
        large(44,object,sizeof object);
        assert(!g.scene.objects[index].noCamera);
        send(47,object,2);
        send(169,object,2);
        assert(g.scene.findSlot(7)<0);
        int world=1;
        send(48,&world,4);
        uint8_t model[39]={0,0,0,0,2,0,0,0,2,1,0,0,0,0x39,5,0,0,0x18,0xfc,0xff,0xff};
        model[29]=model[33]=9;
        large(179,model,sizeof model);
        model[0]=1;
        --model[17];
        large(179,model,sizeof model);
        auto& d=g.downloads;
        assert(d.index(-1000)==0 && d.index(-1001)==1);
        const unsigned rev=d.revision;
        d.cursor=2;
        d.stage=Downloads::Url;
        send(180,object,1);
        assert(d.revision==rev);
        send(180,nullptr,0);
        assert(d.index(-1000)<0 && d.index(-1001)==1 && d.world==1);
        assert(d.cursor==2 && d.stage==Downloads::Url && d.revision==rev+1);
        send(180,nullptr,0);
        assert(d.revision==rev+1);
        d.models[1].ready=3;
        d.refresh(0);
        unsigned request=0,crc=0;
        assert(!d.tick(cfg,100,request,crc) && request==184);
        send(185,nullptr,0);
        model[0]=0;
        ++model[17];
        large(179,model,sizeof model);
        assert(d.received==2 && !d.removedFirst && d.index(-1000)==0);
        d.stage=Downloads::Url;
        send(180,nullptr,0);
        assert(d.stage==Downloads::Scan && d.index(-1001)==1);
        assert(!g.unknownRpcs);
        g.leave();
        assert(!g.steering.delay && !g.drunkStrength() && !d.removedFirst);
    }
    puts("DL registrations, model record zero, steering delay and object camera collision OK");
}

static void targetLifetimeChecks() {
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=0;
    auto send=shortRpc(g);
    auto sendLong=longRpc(g);
    uint8_t enabled=128;
    send(170,&enabled,1);

    uint8_t car[28]={188,2,155,1};
    send(164,car,sizeof car);
    g.cameraTarget(1,700);
    assert(g.visibility.last[1]==700);
    send(165,car,2);
    assert(g.visibility.last[1]==65535);

    uint8_t player[27]={7};
    send(32,player,sizeof player);
    g.cameraTarget(2,7);
    g.weaponTarget(7);
    unsigned before=io.sends;
    send(163,player,2);
    assert(io.sends==before+2 && g.visibility.last[2]==65535);
    send(163,player,2);
    g.cameraTarget(4,65535);
    g.weaponTarget();
    assert(io.sends==before+2);
    send(32,player,sizeof player);
    g.cameraTarget(2,7);
    assert(io.sends==before+3);
    send(138,player,2);
    assert(io.sends==before+4 && g.visibility.last[2]==65535);

    uint8_t crate[40]={9,0,200,4};
    memset(crate+35,255,4);
    sendLong(44,crate,sizeof crate);
    g.cameraTarget(0,9);
    sendLong(44,crate,39);
    assert(g.visibility.last[0]==9);
    sendLong(44,crate,sizeof crate);
    assert(g.visibility.last[0]==65535);

    // The object and actor share a number but have independent lifetimes.
    uint8_t actor[27]={9,0,25};
    send(171,actor,sizeof actor);
    g.cameraTarget(0,9);
    g.weaponTarget(65535,9);
    before=io.sends;
    send(172,actor,2);
    assert(io.sends==before+1 && g.visibility.last[0]==9);
    send(171,actor,sizeof actor);
    g.cameraTarget(3,9);
    g.weaponTarget(65535,9);
    send(171,actor,26);
    assert(io.sends==before+3 && g.visibility.last[3]==9);
    send(171,actor,sizeof actor);
    assert(io.sends==before+5 && g.visibility.last[3]==65535);
    puts("Camera and weapon target lifetime checks OK");
}
#endif
static void physicsChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    g.id=0;
    // Populate from the far end of each server ID space. The extra
    // stream-in must not displace a live entity or corrupt its handle.
    auto setId=[](uint8_t* bytes,unsigned id) { bytes[0]=uint8_t(id); bytes[1]=uint8_t(id>>8); };
    auto sendLong=longRpc(g);
    uint8_t ent[28]={};
    for (unsigned model:{537u,538u,449u}) {
        setId(ent,90); setId(ent+2,model);
        send(164,ent,28);
        assert(g.vehicle(90) && g.vehicle(90)->railEngine());
        for (unsigned n=1;n<=3;n++) {
            auto* coach=g.vehicle(90+n);
            if (model==449) assert(!coach);
            else assert(coach && coach->trainHead==90 && coach->model==model+32);
        }
        uint8_t link[]={90,0,3};
        send(65,link,3);
        for (unsigned n=0;n<(model==449 ? 1u : 4u);n++)
            assert(g.vehicle(90+n)->interior==3 && !g.visibleCar(*g.vehicle(90+n)));
        setId(ent,92); setId(ent+2,411); send(164,ent,28);
        link[2]=13;
        send(65,link,3);
        assert(g.visibleCar(*g.vehicle(90)));
        link[2]=6;
        send(65,link,3);
        assert(g.vehicle(92)->interior==0 && g.visibleCar(*g.vehicle(92)));
        setId(ent,90); send(165,ent,2);
        assert(!g.vehicle(90) && !g.vehicle(91) && !g.vehicle(93));
        assert(g.vehicle(92) && !g.vehicle(92)->trainHead);
        setId(ent,92); send(165,ent,2);
    }
    memset(ent,0,sizeof ent);
    for (unsigned i=0;i<=Session::MaxRemote;i++) {
        setId(ent,999-i);
        send(32,ent,28);
        assert(bool(g.findRemote(999-i))==(i<Session::MaxRemote));
    }
    assert(g.findRemote(999)==&g.peers[0]);
    const unsigned queuedPlayer=999-Session::MaxRemote;
    uint8_t skin[8]={};
    setId(skin,queuedPlayer); setId(skin+4,285); send(153,skin,8);
    for (unsigned bad : {74u,312u,65535u}) {
        setId(skin+4,bad); send(153,skin,8);
    }
    setId(ent,7); send(32,ent,28); send(163,ent,2);
    setId(ent,999); send(163,ent,2);
    assert(g.findRemote(queuedPlayer)==&g.peers[0] && g.peers[0].to.skin==285);
    setId(ent,queuedPlayer); send(163,ent,2);
    assert(!g.findRemote(7));
    setId(ent,1); send(32,ent,28);
    assert(!g.findRemote(999) && g.findRemote(1)==&g.peers[0]);
    setId(ent,1); send(163,ent,2);
    for (unsigned i=1;i<Session::MaxRemote;i++) { setId(ent,999-i); send(163,ent,2); }
    // Fill the stock streamed pools and force the last deferred ID through
    // every overflow page, including indices beyond the old byte limit.
    for (int i=1;i<=200;i++) { setId(ent,i); send(32,ent,28); }
    setId(skin,200); setId(skin+4,311); send(153,skin,8);
    constexpr int swaps=entity_limits::Vehicles>=32 ? 4 : 2;
    for (int i=0;i<swaps+1;++i) g.peers[i].to.x=100;
    g.peers[0].surf.object=55;
    g.peers[0].door={9,1,0,false,false};
    g.watch.rpc=126; g.watch.target=200;
    g.prioritize({});
    assert(g.findRemote(200)==&g.peers[0] && !g.findRemote(1));
    assert(g.seatBusy(9,1)); // Player 1 still owns the reservation while deferred.
    for (int i=1;i<swaps;++i) assert(g.findRemote(Session::MaxRemote+i)==&g.peers[i]);
    assert(g.findRemote(swaps+1)==&g.peers[swaps]);
    g.watch={};
    // The displaced peer must not ride a replacement using the same ID.
    uint8_t removedSupport[]={55,0};
    send(47,removedSupport,2);
    g.watch={126,1,1,1};
    g.prioritize({});
    assert(g.findRemote(1) && !g.findRemote(1)->surf.object);
    g.watch={};
    for (int i=1;i<200;i++) { setId(ent,i); send(163,ent,2); }
    assert(g.findRemote(200) && g.findRemote(200)->to.skin==311);
    assert(!g.seatBusy(9,1));
    setId(ent,200); send(163,ent,2);
    setId(ent+2,411);
    for (int i=1;i<=700;i++) { setId(ent,i); send(164,ent,28); }
    uint8_t lock[]={188,2,1,1};
    send(161,lock,sizeof lock);
    g.cars[0].pos.x=200;
    for (int i=1;i<=swaps+1;++i) g.cars[i].pos.x=100;
    g.boarding=Session::MaxCars;
    g.cars[Session::MaxCars-1].pos.x=300;
    g.prioritize({},Surf{1});
    assert(g.vehicle(1)==&g.cars[0] && g.vehicle(g.boarding)==&g.cars[Session::MaxCars-1]);
    for (int i=1;i<=swaps;++i) assert(g.vehicle(Session::MaxCars+i)==&g.cars[i]);
    assert(g.vehicle(swaps+2)==&g.cars[swaps+1]);
    g.boarding=0;
    // A watched passenger needs the same priority as a directly watched car.
    setId(ent,200); setId(ent+2,0); send(32,ent,28);
    assert(g.findRemote(200));
    g.findRemote(200)->car=699;
    g.watch={126,200,1,1};
    g.prioritize({});
    assert(g.vehicle(699) && !g.vehicle(700));
    g.watch={};
    send(163,ent,2);
    // The camera follows an object on a deferred vehicle, even if the
    // vehicle would lose a distance tie with the current pool.
    uint8_t mounted[65]={8,0,200,4};
    setId(mounted+35,700); setId(mounted+37,65535);
    sendLong(44,mounted,sizeof mounted);
    send(81,mounted,2);
    assert(g.preview.object==8);
    g.prioritize({});
    assert(g.vehicle(700));
    send(47,mounted,2);
    assert(g.preview.object<0);
    // Force another deferred vehicle back into the active pool.
    g.vehicle(700)->hp=1000;
    g.vehicle(700)->pos.x=500;
    g.prioritize({});
    assert(!g.vehicle(700));
    setId(ent+2,411);
    uint8_t forced[]={188,2,0};
    send(70,forced,sizeof forced);
    assert(g.riding==700 && g.vehicle(700));
    send(71,nullptr,0);
    for (int i=1;i<700;i++) { setId(ent,i); send(165,ent,2); }
    assert(g.vehicle(700) && g.vehicle(700)->locked==1);
    setId(ent,700); send(165,ent,2);
    puts("200 peers, 700 vehicles and deferred changes through final promotion OK");
    for (int i=0;i<=Session::MaxCars;i++) {
        setId(ent,1999-i);
        send(164,ent,28);
        assert(bool(g.vehicle(1999-i))==(i<Session::MaxCars));
    }
    const unsigned queuedCar=1999-Session::MaxCars;
    // RPCs 148/149 must reach a deferred cab. Its visible trailer must
    // reject unoccupied motion until detached, even before promotion.
    uint8_t attach[4]{};
    setId(attach,1998); setId(attach+2,queuedCar);
    const float still[3]{};
    send(148,attach,4);
    g.motion(1998,{},still,still,500,false);
    assert(g.vehicle(1998)->hp!=500);
    send(149,attach+2,2);
    g.motion(1998,{},still,still,500,false);
    assert(g.vehicle(1998)->hp==500);
    send(148,attach,4);
    float hp=430;
    uint8_t life[6]={};
    setId(life,queuedCar); memcpy(life+2,&hp,4); send(147,life,6);
    setId(ent,1999); send(165,ent,2);
    assert(g.vehicle(queuedCar)==&g.cars[0] && g.cars[0].hp==430);
    assert(g.cars[0].trailer==1998);
    setId(ent,queuedCar); send(165,ent,2);
    setId(ent,1); send(164,ent,28);
    assert(!g.vehicle(1999) && g.vehicle(1)==&g.cars[0]);
    setId(ent,1); send(165,ent,2);
    for (int i=1;i<Session::MaxCars;i++) { setId(ent,1999-i); send(165,ent,2); }
    // Full 63-byte stream-in, including the 14 component bytes and
    // one-based paintjob. Follow it with incremental events and ID reuse.
    {
        uint8_t vehicle[63]={};
        setId(vehicle,99); setId(vehicle+2,560);
        vehicle[22]=1; vehicle[23]=2; vehicle[28]=3;
        vehicle[40]=139; vehicle[41]=11; vehicle[53]=74; vehicle[54]=2;
        vehicle[55]=3; memset(vehicle+59,255,4);
        sendLong(164,vehicle,sizeof vehicle);
        auto* v=g.vehicle(99);
        assert(v && v->interior==3 && !g.visibleCar(*v));
        const uint8_t outside[]={99,0,0};
        send(65,outside,2);
        assert(!g.visibleCar(*v));
        send(65,outside,3);
        assert(!v->interior && g.visibleCar(*v));
        const uint8_t params[]={99,0,1,1};
        send(161,params,3);
        assert(v && !v->objective);
        send(161,params,sizeof params);
        assert(v->objective && v->locked==1 && v->paramsDirty);
        const uint8_t unlock[]={99,0,0,0};
        send(161,unlock,sizeof unlock);
        assert(v->objective && !v->locked);
        send(161,params,sizeof params);
        uint8_t doors[]={99,0,1,0,1,0,1,0,1,1,0,1,0,1,0,1,1,0};
        send(24,doors,17);
        assert(v->locked==1);
        send(24,doors,18);
        assert(!v->locked && v->siren && v->alarm==1 && v->engine==1 && !v->lights);
        assert(v->hinges[0]==1 && !v->hinges[1] && !v->hinges[2] && v->hinges[3]==1);
        assert(!v->hinges[4] && v->hinges[5]==1 && v->openWindows==9);
        doors[8]=0;
        send(24,doors,sizeof doors);
        assert(!v->objective);
        assert(v && v->paintjob==1 && v->primary==3 && v->secondary==2);
        assert(v->upgrades[2]==139 && v->upgrades[8]==11 && v->upgrades[12]==74);
        uint8_t event[18]={255,255,2,0,0,0,99};
        setId(event+10,1169);
        send(96,event,17);
        assert(!v->upgrades[14]);
        send(96,event,18);
        assert(v->upgrades[14]==170);
        setId(event+10,65535); send(96,event,18);
        assert(v->upgrades[14]==170);
        setId(vehicle+2,1169); send(57,vehicle,4);
        assert(!v->upgrades[14]);
        send(165,vehicle,2);
        setId(vehicle+2,560); send(164,vehicle,28);
        v=g.vehicle(99);
        assert(v && v->paintjob==-1 && !v->upgrades[8]);
        unsigned prior=io.sends;
        g.peers[0].id=7; g.peers[0].car=99; g.peers[0].health=100;
        g.reportVehicleDeath(99);
        assert(io.sends==prior && !v->deathReported);
        g.peers[0]={};
        g.riding=99; g.seat=1;
        v->hp=1000;
        assert(!g.tuning(99,1,0));
        v->hp=0;
        g.reportVehicleDeath(99);
        assert(io.sends==prior);
        g.seat=0;
        assert(!g.tuning(99,1,1));
        v->hp=1000;
        assert(!g.tuning(98,1,0) && !g.tuning(99,3,256,0) && !g.tuning(99,2,999));
        assert(g.tuning(99,1,1) && g.tuning(99,2,1010) && g.tuning(99,3,45,120));
        assert(v->paintjob==1 && v->upgrades[8]==11 && v->primary==45 && v->secondary==120);
        v->hp=0;
        prior+=3;
        g.reportVehicleDeath(99); g.reportVehicleDeath(99);
        assert(io.sends==prior+1 && v->deathReported);
        uint8_t repair[6]={99};
        float restored=1000;
        memcpy(repair+2,&restored,4);
        send(147,repair,6);
        assert(!v->deathReported);
        g.reportVehicleDeath(99);
        assert(io.sends==prior+1); // Healthy vehicle.
        g.clearSeat();
        v->hp=0;
        g.reportVehicleDeath(99);
        assert(io.sends==prior+2); // Last driver after exit.
        uint8_t driver[28]={8};
        send(32,driver,28);
        auto* peer=g.findRemote(8);
        assert(peer);
        peer->car=99;
        g.riding=99;
        g.seat=1;
        g.controllable=false;
        uint8_t shop[18]={8,0,4,0,0,0,99,0,0,0,1,0,0,0,3};
        send(96,shop,18);
        assert(g.passengerShop.car==99 && g.world.interior==3 && v->interior==3);
        shop[10]=0;
        send(96,shop,18);
        assert(!g.passengerShop.car && !g.world.interior && !v->interior && !g.controllable);
        shop[10]=1;
        send(96,shop,18);
        send(71,nullptr,0);
        g.update(2);
        assert(!g.passengerShop.car && !g.world.interior && !v->interior);
        send(163,driver,2);
        send(165,vehicle,2);
        puts("Vehicle death ownership, duplicate suppression and repair OK");
        puts("Full tuning stream-in, updates, malformed events, removal and ID reuse OK");
    }
    uint8_t crate[40]={0,0,200,4};
    memset(crate+35,255,4);
    for (int i=0;i<=Scene::Capacity;i++) {
        setId(crate,1999-i);
        assert(g.scene.rpc(44,crate,sizeof crate,0));
        assert(g.scene.findSlot(1999-i)==(i<Scene::Capacity ? i : -1));
    }
    const int queuedObject=1999-Scene::Capacity;
    assert(g.scene.rpc(169,crate,2,0,&g.downloads));
    assert(g.scene.waiting.find(queuedObject)->noCamera);
    uint8_t pos[14]={};
    float objectX=123;
    setId(pos,queuedObject); memcpy(pos+2,&objectX,4);
    g.scene.rpc(45,pos,sizeof pos,0);
    setId(crate,3); g.scene.rpc(44,crate,sizeof crate,0);
    setId(crate,4); g.scene.rpc(44,crate,sizeof crate,0);
    setId(crate,3); g.scene.rpc(47,crate,2,0);
    // A queued moving platform must already be at its live pose in the
    // frame that a destroy frees a physics slot.
    assert(g.scene.waiting.find(queuedObject)->pos[0]==123);
    uint8_t lift[42]={};
    setId(lift,queuedObject);
    float route[]={123,0,0,123,0,10,2,0,0,180};
    memcpy(lift+2,route,sizeof route);
    g.scene.rpc(99,lift,sizeof lift,0);
    setId(crate,1999); g.scene.rpc(47,crate,2,2500);
    assert(g.scene.findSlot(queuedObject)==0 && g.scene.objects[0].pos[0]==123);
    assert(g.scene.objects[0].noCamera);
    assert(g.scene.objects[0].pos[2]==5 && fabsf(g.scene.objects[0].rot[2]-90)<.001f);
    setId(crate,queuedObject); g.scene.rpc(47,crate,2,0);
    assert(g.scene.findSlot(4)==0 && g.scene.findSlot(3)<0);
    setId(crate,4); g.scene.rpc(47,crate,2,0);
    setId(crate,1); g.scene.rpc(44,crate,sizeof crate,0);
    assert(g.scene.findSlot(1999)<0 && g.scene.findSlot(1)==0);
    setId(crate,5); g.scene.rpc(44,crate,sizeof crate,0);
    assert(g.scene.waiting.count==1);
    g.scene.reset();
    assert(!g.scene.waiting.count && g.scene.findSlot(1)<0);
    for (int i=1;i<=1000;i++) {
        setId(crate,i);
        g.scene.rpc(44,crate,sizeof crate,0);
    }
    assert(g.scene.ordinary==1000 && g.scene.waiting.find(1000));
    for (int i=1;i<=1000-Scene::Capacity;i++) {
        setId(crate,i);
        g.scene.rpc(47,crate,2,0);
    }
    assert(!g.scene.waiting.count && g.scene.findSlot(1000)>=0);
    assert(g.scene.waiting.entries.size()==32);
    g.scene.reset();
    assert(g.scene.waiting.entries.size()==32);
    for (int i=1;i<=Scene::Capacity+12;i++) {
        setId(crate,i);
        g.scene.rpc(44,crate,sizeof crate,0);
    }
    // Protect the surf object and exchange several distant slots at once.
    // Equal scores preserve stream order and a second tick stays stable.
    g.scene.objects[0].pos[0]=100;
    for (int i=1;i<=12;i++) g.scene.objects[i].pos[0]=80;
    g.scene.objects[13].pos[0]=70;
    for (unsigned i=0;i<g.scene.waiting.count;i++)
        g.scene.waiting.entries[g.scene.waiting.order[i]].pos[0]=60;
    g.scene.waiting.find(Scene::Capacity+12)->pos[0]=10;
    g.update(303);
    g.prioritize({},Surf{0,{},1});
    assert(g.scene.findSlot(1)==0 && g.scene.findSlot(Scene::Capacity+12)==1);
    constexpr int limit=entity_limits::Vehicles>=32 ? 8 : 4;
    for (int i=1;i<limit;i++) assert(g.scene.findSlot(Scene::Capacity+i)==i+1);
    assert(g.scene.findSlot(Scene::Capacity+limit)<0);
    g.update(402);
    g.prioritize({},Surf{0,{},1});
    assert(g.scene.findSlot(Scene::Capacity+limit)<0);
    for (unsigned t=403;t<=703;t+=100) {
        g.update(t);
        g.prioritize({},Surf{0,{},1});
    }
    for (int i=1;i<=12;++i) {
        assert(g.scene.findSlot(Scene::Capacity+i)>=0);
        assert(g.scene.waiting.find(i+1));
    }
    assert(g.scene.findSlot(1)==0 && g.scene.findSlot(14)==13);
    g.scene.reset();
    // A queued grandchild inherits the root position, even if the
    // intermediate attachment still has its distant creation coordinates.
    for (int i=1;i<=Scene::Capacity+1;i++) {
        setId(crate,i);
        g.scene.rpc(44,crate,sizeof crate,0);
    }
    auto& branch=g.scene.objects[1];
    branch.target=Scene::Object::Parent;
    branch.parent=1;
    branch.pos[0]=900;
    auto* leaf=g.scene.waiting.find(Scene::Capacity+1);
    assert(leaf);
    leaf->target=Scene::Object::Parent;
    leaf->parent=2;
    g.scene.objects[2].pos[0]=80;
    g.update(803);
    g.prioritize({});
    assert(g.scene.findSlot(Scene::Capacity+1)==2 && g.scene.findSlot(2)==1);
    // A cycle must neither trap its slots nor become a camera target.
    g.scene.objects[0].target=Scene::Object::Parent;
    g.scene.objects[0].parent=2;
    setId(crate,1);
    send(81,crate,2);
    assert(g.preview.object<0);
    g.update(903);
    g.prioritize({});
    assert(g.scene.findSlot(3)>=0 && g.scene.findSlot(1)<0);
    g.scene.reset();
    puts("Nested object priority, cycle recovery and deferred surf cleanup OK");
    // Exercise all 16 overrides on every DL slot, including deferred objects.
    const auto baseBytes=mem::tagBytes(mem::TAG_WORLD);
    uint8_t tint[]={0,0,1,0,255,255,0,0,0,0,0,255};
    for (int i=1;i<=Scene::MaxObjects;++i) {
        setId(crate,i);
        assert(g.scene.rpc(44,crate,sizeof crate,0));
        setId(tint,i);
        for (unsigned j=0;j<16;++j) {
            tint[3]=tint[8]=uint8_t(j);
            assert(g.scene.rpc(84,tint,sizeof tint,0));
        }
    }
    assert(g.scene.ordinary==2000 && g.scene.materialCount==32000 && !g.scene.materialFailures);
    auto verifyMaterials=[&](const Scene::Object& o) {
        for (int j=0;j<16;++j) {
            assert(o.material[j]);
            const auto& m=g.scene.materials[o.material[j]-1];
            assert(m.owner==o.id && m.index==j && m.value.color==(0xff000000u|unsigned(j)));
        }
    };
    for (const auto& o:g.scene.objects) verifyMaterials(o);
    for (unsigned i=0;i<g.scene.waiting.count;++i)
        verifyMaterials(g.scene.waiting.entries[g.scene.waiting.order[i]]);
    // Promote a queued child and parent for the camera, then a different
    // player object for editing. Neither action may steal the surf slot.
    g.prioritize({},Surf{0,{},1});
    auto* queued=g.scene.waiting.find(1999);
    assert(queued);
    queued->target=Scene::Object::Parent;
    queued->parent=1998;
    setId(crate,1999);
    send(81,crate,2);
    assert(g.preview.object==1999 && g.scene.findSlot(1998)>=0 && g.scene.findSlot(1999)>=0);
    verifyMaterials(g.scene.objects[g.scene.findSlot(1999)]);
    uint8_t edit[]={0x80|0x68,0x03,0x80}; // local bit followed by 2000 (D0 07)
    send(117,edit,sizeof edit);
    assert(g.editor.mode==117 && g.editor.local && g.editor.slot==g.scene.findSlot(2000));
    assert(g.scene.findSlot(1)==0 && g.scene.findSlot(1999)>=0);
    auto& edited=g.scene.objects[g.editor.slot];
    assert(edited.id==2000);
    tint[8]=88;
    send(84,tint,sizeof tint);
    send(28,nullptr,0);
    assert(!g.editor.mode && g.scene.materials[edited.material[15]-1].value.color==0xff000058);
    setId(crate,2000);
    assert(g.scene.rpc(44,crate,sizeof crate,0));
    assert(!edited.material[15] && g.scene.materialCount==31984);
    setId(crate,1999);
    send(47,crate,2);
    g.scene.reset();
    assert(g.scene.materials.size()==32 && !g.scene.materialCount && !g.scene.ordinary);
    assert(mem::tagBytes(mem::TAG_WORLD)==baseBytes);
    puts("2000 objects, 32000 overrides, deferred camera and editing, material reset OK");
    printf("Stream capacity %u peers, %d vehicles, %d objects, deferred updates, cancellation and reuse OK\n",
           Session::MaxRemote,Session::MaxCars,Scene::Capacity);
    uint8_t style[]={0,0,5};
    send(89,style,2);
    assert(g.fightingStyle==4);
    send(89,style,3);
    assert(g.fightingStyle==5);
    style[2]=14;
    send(89,style,3);
    assert(g.fightingStyle==5);
    uint8_t stream[28]={7};
    stream[27]=6;
    send(32,stream,28);
    assert(g.peers[0].id==7 && g.peers[0].fightingStyle==6);
    style[0]=7; style[2]=15;
    send(89,style,3);
    assert(g.peers[0].fightingStyle==15 && g.fightingStyle==5);
    send(163,style,2);
    send(32,stream,27);
    assert(g.peers[0].fightingStyle==4);
    send(163,style,2);
    uint8_t tag[]={7,0,0};
    send(80,tag,3);
    assert(g.scores[7].hiddenTag);
    tag[2]=1;
    send(80,tag,3);
    assert(!g.scores[7].hiddenTag);
    uint8_t enabled=128;
    send(170,&enabled,1);
    unsigned before=io.sends;
    g.cameraTarget(2,7);
    g.cameraTarget(2,7);
    assert(io.sends==before+1 && g.visibility.last[2]==7);
    g.cameraTarget(4,65535);
    assert(io.sends==before+2 && g.visibility.last[2]==65535);
    enabled=0;
    send(170,&enabled,1);
    g.cameraTarget(1,1);
    assert(io.sends==before+2);
    uint8_t object[]={9,0};
    send(81,object,2);
    assert(g.preview.object<0);
    setId(crate,9);
    assert(g.scene.rpc(44,crate,sizeof crate,0));
    uint8_t material[]={9,0,1,2,0xf7,4,7,'b','o','x','.','T','x','D',3,'o','a','k',1,2,3,4};
    send(84,material,sizeof material);
    const auto& applied=g.scene.materials[0];
    assert(applied.owner==9 && applied.index==2 && !strcmp(applied.value.txd,"box"));
    assert(!strcmp(applied.value.texture,"oak") && applied.value.color==0x04030201);
    material[8]='/';
    send(84,material,sizeof material);
    assert(!strcmp(applied.value.txd,"box"));
    send(81,object,2);
    assert(g.preview.object==9);
    sendLong(44,crate,39);
    assert(g.preview.object==9);
    sendLong(44,crate,sizeof crate);
    assert(g.preview.object<0);
    send(81,object,2);
    float point[]={1,2,3};
    send(158,point,sizeof point);
    assert(g.preview.object==9 && g.preview.look);
    send(157,point,sizeof point);
    assert(g.preview.object<0 && g.preview.camera);
    send(81,object,2);
    send(47,object,2);
    assert(g.preview.object<0 && !g.preview.camera && !g.preview.look);
    // Player object 9 follows an unaligned scope bit. A short edit
    // request must not capture input or reuse a previously removed slot.
    uint8_t begin[]={0x84,0x80,0};
    send(117,begin,sizeof begin);
    assert(!g.editor.mode);
    auto& prop=g.scene.objects[0];
    assert(g.scene.rpc(44,crate,sizeof crate,0));
    send(117,begin,2);
    assert(!g.editor.mode);
    send(117,begin,sizeof begin);
    assert(g.editor.mode==117 && g.editor.local && g.editor.slot==0);
    g.changeObject(1);
    assert(prop.pos[0]>.09f);
    // Incomplete creates, deletes and attachments cannot cancel an edit.
    sendLong(44,crate,39);
    send(47,crate,3);
    uint8_t attachment[28]={9,0,0xe8,3};
    send(75,attachment,sizeof attachment);
    send(75,attachment,27);
    sendLong(99,crate,sizeof crate);
    assert(g.editor.mode==117 && prop.pos[0]>.09f && !prop.target);
    send(28,nullptr,0);
    assert(!g.editor.mode && prop.pos[0]==0);
    send(117,begin,sizeof begin);
    g.changeObject(1);
    attachment[2]=7; attachment[3]=0;
    material[8]='b';
    send(84,material,sizeof material);
    send(75,attachment,sizeof attachment);
    assert(!g.editor.mode && prop.pos[0]==0 && prop.target==Scene::Object::Player && prop.parent==7);
    assert(prop.material[2] && g.scene.materials[prop.material[2]-1].value.color==0x04030201);
    send(117,begin,sizeof begin);
    send(47,object,2);
    assert(!g.editor.mode && prop.id<0);
    uint8_t slot[]={10,0,0,0};
    send(116,slot,sizeof slot);
    assert(!g.editor.mode);
    prop.id=65536+10*g.id;
    prop.target=Scene::Object::Player;
    prop.bone=2;
    prop.model=1238;
    slot[0]=0;
    send(116,slot,sizeof slot);
    assert(g.editor.mode==116);
    uint8_t invalidItem[7]={uint8_t(g.id),uint8_t(g.id>>8),0,0,0,0,128};
    send(113,invalidItem,sizeof invalidItem);
    assert(g.editor.mode==116 && prop.model==1238);
    unsigned count=io.sends;
    g.editor.axis=6;
    g.changeObject(1);
    assert(prop.scale[0]>1 && io.sends==count);
    g.finishObject(false);
    assert(!g.editor.mode && prop.scale[0]==1 && io.sends==count+1);
    prop={};
    {
        Remote paused{};
        paused.id=7;
        paused.synced=true;
        paused.speed=1;
        g.update(904);
        paused.time=uint32_t(904-1499);
        assert(!g.playerPaused(paused));
        --paused.time;
        assert(g.playerPaused(paused));
        paused.seat=1;
        assert(!g.playerPaused(paused));
        paused.time=uint32_t(904-3000);
        assert(g.playerPaused(paused));
        paused.health=0;
        assert(!g.playerPaused(paused));
    }
    g.visibility.mode=1;
    uint8_t roster[]={7,0,255,128,255,40,0,1,'A'};
    send(137,roster,sizeof roster);
    // Player 3 hidden, player 7 at (-2, 4, -1), packed after two presence bits.
    uint8_t markers[]={0,0,50,122,208,2,0,0,0,3,0,3,128,127,191,193,0,63,255,192};
    g.datagram(markers,sizeof markers);
    assert(g.visibility.snapshot && !g.scores[3].marked && g.scores[7].marked);
    assert(g.scores[7].x==-2 && g.scores[7].y==4 && g.scores[7].z==-1);
    markers[4+1]=3;
    markers[11]=4;
    g.datagram(markers,sizeof markers);
    assert(g.scores[7].marked && !g.scores[8].marked);
    markers[3]=40; markers[5]=0;
    g.datagram(markers,9);
    assert(g.scores[7].marked); // An omitted ID keeps its last status.
    {
        float rx,ry;
        assert(g.radarPlayer(7,rx,ry) && rx==-2 && ry==4);
        g.visibility.mode=2;
        assert(!g.radarPlayer(7,rx,ry));
        float precise=13.25f;
        memcpy(stream+7,&precise,4);
        stream[23]=255;
        send(32,stream,28);
        assert(g.radarPlayer(7,rx,ry) && rx==precise);
        g.visibility.mode=1;
        assert(g.radarPlayer(7,rx,ry) && rx==precise);
        send(163,roster,2);
        assert(g.radarPlayer(7,rx,ry) && rx==-2 && ry==4);
        send(32,stream,28);
        uint8_t teamChange[]={7,0,3};
        send(69,teamChange,3);
        assert(g.findRemote(7)->team==3);
        uint8_t colour[]={7,0,0,0x33,0x22,0x11};
        send(72,colour,sizeof colour);
        assert(g.scores[7].rgb==0x112233 && !g.radarPlayer(7,rx,ry));
        colour[2]=255;
        send(72,colour,sizeof colour);
        assert(g.radarPlayer(7,rx,ry));
        uint8_t hide[]={0,0,50,57,208,1,0,0,0,7,0,0};
        g.datagram(hide,sizeof hide);
        assert(!g.radarPlayer(7,rx,ry) && g.scores[7].markerKnown);
        g.cars[0].id=42; g.cars[0].driverId=7;
        send(138,roster,2);
        assert(!g.findRemote(7) && !*g.nickname(7) && g.cars[0].driverId==65535);
        g.cars[0]={};
        markers[3]=122; markers[5]=2; markers[11]=3;
        g.datagram(markers,sizeof markers);
        assert(!g.scores[7].marked && !g.radarPlayer(7,rx,ry));
        send(137,roster,sizeof roster);
        assert(!g.scores[7].markerKnown && !g.scores[7].hiddenTag);
        send(138,roster,2);
    }
    assert(mp::inWorld(19999,-19999,199999) && mp::inWorld(-6400,7250,-999));
    assert(!mp::inWorld(20000,0,0) && !mp::inWorld(0,-20000,0));
    assert(!mp::inWorld(0,0,-1000) && !mp::inWorld(0,0,200000));
    assert(!mp::inWorld(NAN,0,0) && !mp::inWorld(0,INFINITY,0));
    float bounds[]={20,-20,45,-12};
    send(17,bounds,16);
    float x=24,y=-20;
    assert(g.world.bounds.constrain(x,y)==3 && x==20 && y==-12);
    bounds[0]=-100;
    send(17,bounds,16);
    assert(g.world.bounds.xmax==20);
    enabled=1; send(15,&enabled,1); // Release the earlier shop freeze.
    float v[]={.25f,-.5f,1};
    send(90,v,11);
    assert(!g.launch.pending);
    send(90,v,12);
    assert(g.launch.pending && g.launch.x==12.5f && g.launch.y==-25 && g.launch.z==50);
    uint8_t car[13]={1};
    memcpy(car+1,v,12);
    g.riding=11; g.seat=1;
    send(91,car,13);
    assert(!g.angular.pending);
    g.seat=0;
    send(91,car,12);
    assert(!g.angular.pending);
    car[0]=2;
    send(91,car,13);
    assert(!g.angular.pending && !g.linear.pending);
    car[0]=1;
    send(91,car,13);
    assert(g.angular.pending && g.angular.vehicle==11 && g.angular.z==50);
    car[0]=0; send(91,car,13);
    assert(g.linear.pending && g.linear.x==12.5f);
    send(12,v,12);
    assert(!g.riding && !g.launch.pending && !g.linear.pending && !g.angular.pending);
    auto& target=g.cars[0];
    target={11,411}; g.carSlot[11]=1;
    float fractional=.75f;
    send(14,&fractional,4);
    assert(g.health==.75f && !g.dead());
    fractional=125.5f;
    send(66,&fractional,4);
    assert(g.armour==125.5f);
    fractional=150.5f;
    send(14,&fractional,4);
    assert(g.health==150.5f);
    float invalidHealth=NAN;
    send(14,&invalidHealth,4);
    assert(g.health==150.5f);
    fractional=100;
    send(14,&fractional,4);
    fractional=0;
    send(66,&fractional,4);
    uint8_t condition[6]={11,0};
    fractional=999.75f;
    memcpy(condition+2,&fractional,4);
    send(147,condition,6);
    assert(target.hp==999.75f);

    uint8_t warp[]={11,0,1};
    target.hp=0;
    send(70,warp,3);
    assert(!g.riding);
    target.hp=1000;
    g.peers[0].id=8; g.peers[0].car=11; g.peers[0].health=100;
    warp[2]=0; send(70,warp,3);
    assert(!g.riding); // CPed::PutIntoVehicle refuses an occupied driver seat.
    warp[2]=1;
    g.gear.give(46,1); g.gear.selected=46;
    send(70,warp,3);
    assert(g.riding==11 && g.seat==1 && !g.gear.selected && g.gear.has(46));
    send(71,nullptr,0);
    assert(g.exitRequested && g.riding==11 && !g.switchSeat());
    g.peers[0]={};
    warp[2]=0;
    send(70,warp,3);
    assert(!g.exitRequested && g.riding==11 && !g.seat);
    for (int model:{538,570}) {
        target.model=model;
        send(71,nullptr,0);
        assert(!g.exitRequested && g.riding==11);
    }
    target.model=411;
    send(71,nullptr,0);
    send(13,v,12);
    assert(g.findZ && !g.riding && !g.exitRequested);
    send(70,warp,3);
    assert(!g.findZ && !g.moved && g.riding==11);
    send(12,v,12);
    enabled=0;
    send(15,&enabled,1); send(90,v,12);
    assert(!g.controllable && !g.launch.pending);
    enabled=1;
    send(15,&enabled,1); send(90,v,12);
    assert(g.controllable && g.launch.pending);
    float gravity=.003f;
    send(146,&gravity,4);
    assert(g.world.gravity==gravity);
    float invalid=NAN;
    send(146,&invalid,4);
    assert(g.world.gravity==gravity);
    uint8_t blast[20]{};
    memcpy(blast,v,12); blast[12]=12;
    send(79,blast,20);
    blast[12]=13; send(79,blast,20);
    assert(g.blastCount==1 && g.blasts[0].type==12);
    g.leave();
    assert(!g.launch.pending && !g.linear.pending && !g.angular.pending && !g.blastCount);
    assert(g.world.gravity==.008f && !g.world.ghost && g.world.bounds.xmax>3000);
    puts("World bounds, gravity, launch, driver velocity, explosion and reset OK");
#endif
}
void combatChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    // SetPlayerSkillLevel (34), player 7, Colt 45 at level 500.
    uint8_t skill[]={0,0,50,92,20,34,228,0,112,0,0,0,0,15,64,16};
    assert(g.twinWeapon(7,22) && !g.twinWeapon(7,24));
    g.datagram(skill,sizeof skill-1);
    assert(g.twinWeapon(7,22));
    g.datagram(skill,sizeof skill);
    assert(!g.twinWeapon(7,22) && g.twinWeapon(8,22));
    skill[10]=96; // Shared Micro Uzi and TEC-9 skill
    g.datagram(skill,sizeof skill);
    assert(!g.twinWeapon(7,28) && !g.twinWeapon(7,32) && g.twinWeapon(7,26));
    skill[13]=14; skill[14]=144; skill[15]=48; // Invalid level 1001
    g.datagram(skill,sizeof skill);
    assert(!g.twinWeapon(7,28));
    skill[14]=112; // Level 999
    g.datagram(skill,sizeof skill);
    assert(g.twinWeapon(7,28) && g.twinWeapon(7,32));
    // Fill all packed slots on an out-of-stream player. Adjacent levels
    // must survive writes, including the shared rifle and SMG slots.
    for (unsigned i=0;i<11;i++) {
        unsigned level=100*i;
        uint8_t data[]={231,3,uint8_t(i),0,0,0,uint8_t(level),uint8_t(level>>8)};
        send(34,data,sizeof data);
    }
    for (unsigned i=0;i<10;i++) assert(g.weaponSkill(999,22+i)==100*i);
    assert(g.weaponSkill(999,32)==600 && g.weaponSkill(999,33)==1000 && g.weaponSkill(999,34)==1000);
    uint8_t quit[]={231,3,0};
    send(138,quit,sizeof quit);
    assert(g.weaponSkill(999,22)==999 && g.weaponSkill(999,34)==999 && g.weaponSkill(7,22)==500);
    // Server RPCs for GivePlayerWeapon, SetPlayerAmmo and ResetPlayerWeapons.
    const uint8_t give[]={0,0,50,92,20,22,228,1,96,0,0,1,16,0,0,0},ammo[]={0,0,50,52,20,145,225,129,96,144,0},reset[]={0,0,50,28,20,21,224,0};
    g.datagram(give,sizeof give);
    assert(g.gear.selected==22 && g.gear.ammo(22)==17);
    g.datagram(ammo,sizeof ammo);
    assert(g.gear.ammo(22)==9);
    g.datagram(reset,sizeof reset);
    assert(!g.gear.has(22) && g.resetGear);
    // Full lag compensation rotates the offset into target axes.
    for (float heading : {0.f,90.f,-165.f}) {
        Spawn rotated{0,0,0,heading,0,.46f,-.37f};
        float rel[]={.21f,-.73f,.4f};
        HitFrame frame(rotated);
        // Reconstruct the barrel in world space for both van benches,
        // ordinary seats, steep targets and a pitched, banked chassis.
        for (float seat:{0.f,90.f,-90.f}) for (float yaw:{-2.9f,-1.57f,0.f,1.57f,2.9f})
            for (float pitch:{-.95f,0.f,.67f}) {
                const auto local=pc_weapons::seatAim(frame,seat,yaw,pitch);
                float angle=local.yaw+seat*.01745329252f;
                float dir[]={-sinf(angle)*cosf(local.pitch),cosf(angle)*cosf(local.pitch),-sinf(local.pitch)};
                frame.world(dir);
                assert(fabsf(dir[0]+sinf(yaw)*cosf(pitch))<.00001f);
                assert(fabsf(dir[1]-cosf(yaw)*cosf(pitch))<.00001f);
                assert(fabsf(dir[2]+sinf(pitch))<.00001f);
            }
        frame.local(rel);
        frame.world(rel);
        assert(fabsf(rel[0]-.21f)<.0001f && fabsf(rel[1]+.73f)<.0001f && fabsf(rel[2]-.4f)<.0001f);
    }
    HitPose pose;
    for (int k=1;k<=5;k++) pose.set(k,0,0,.15f*k-.15f);
    pose.set(22,.2f,0,.34f);
    pose.set(23,.3f,.25f,.51f);
    pose.set(24,.08f,.5f,.58f);
    const float raised[]={.08f,.46f,.58f};
    float from[]={.3f,-1.f,.51f},ray[]={0,1,0},distance=10;
    assert(pose.trace(from,ray,distance)==6);
    assert(distance>1 && distance<1.25f);
    distance=.5f;
    assert(!pose.trace(from,ray,distance));
    assert(distance==.5f);
    assert(pose.part(raised,100)==6 && !pose.part(raised,200));
    // A delayed shot hit a raised arm before the target moved and turned.
    HitHistory history;
    pose.stamp=0xfffffff0u;
    history.record({10,20,3,90},pose);
    const float reported[]={10-.46f,20+.08f,3+.58f};
    const float worldOffset[]={-.46f,.08f,.58f};
    pose.stamp=55;
    history.record({12,20,3,0},pose);
    assert(history.part(reported,raised,1,200)==6);
    assert(history.part(reported,worldOffset,2,200)==6);
    assert(!history.part(reported,worldOffset,0,200));
    assert(!history.part(reported,raised,1,385));
    history.context(17,1);
    assert(!history.part(reported,raised,1,200));
    history.record({10,20,3,90},pose);
    history.context(17,1);
    assert(history.part(reported,worldOffset,2,200)==6);
    history.context(17,2);
    assert(!history.part(reported,worldOffset,2,200));
    history.record({10,20,3,90},pose);
    history.context(18,2);
    assert(!history.part(reported,worldOffset,2,200));
    history.context(0,0);
    VehicleHistory cars;
    const Spawn oldCar{4,3,2,90,0,.2f,-.4f};
    cars.record(oldCar,0xfffffff0u);
    cars.record({8,3,2,0},55);
    float wheel[]={.9f,1.1f,-.4f};
    HitFrame(oldCar).world(wheel);
    const float contact[]={4+wheel[0],3+wheel[1],2+wheel[2]};
    assert(!cars.local(contact,wheel,385));
    ImpactTime when{};
    assert(cars.local(contact,wheel,200,2,&when));
    assert(when.valid && when.stamp==0xfffffff0u);
    VehicleHistory cover;
    cover.record({0,5,0,0},0xfffffff5u);
    cover.record({5,5,0,0},70);
    Spawn past{};
    assert(cover.cover(200,when,past) && past.x==0);
    assert(!cover.cover(200,{30,true},past)); // 81 ms gap
    assert(!cover.cover(200,{70,false},past));
    assert(!cover.cover(400,when,past));
    cover.clear();
    cover.record({0,5,0,350,0,-.1f,3.1f},0xffffffe2u);
    cover.record({4,5,0,10,0,.1f,-3.1f},30);
    assert(cover.cover(100,{0,true},past));
    assert(fabsf(past.x-2)<.001f && fabsf(past.angle-360)<.001f &&
           fabsf(past.pitch)<.001f && fabsf(past.roll-3.141593f)<.001f);
    assert(cover.cover(100,{15,true},past) && fabsf(past.x-3)<.001f);
    cover.record({40,5,0,10},90);
    assert(!cover.cover(100,{60,true},past)); // never bridge a teleport
    cover.record({40,5,0,100},150);
    assert(!cover.cover(200,{120,true},past));
    for (unsigned k=1;k<=20;k++) cover.record({float(k),5,0,0},150+50*k);
    assert(cover.cover(1200,{1125,true},past) && fabsf(past.x-19.5f)<.001f);
    assert(cars.local(contact,wheel,200,1,&when) && when.valid && when.stamp==0xfffffff0u);
    assert(fabsf(wheel[0]-.9f)<.001f && fabsf(wheel[1]-1.1f)<.001f && fabsf(wheel[2]+.4f)<.001f);
    assert(!cars.stationary(454));
    cars.record({8,3,2,0},455);
    assert(cars.stationary(455));
    cars.record({8,3,2,3},456);
    assert(!cars.stationary(456));
    cars.clear();
    assert(!cars.local(contact,wheel,200));
    // The crouched head and upright chest occupy the same height.
    HitPose low{};
    for (int k=1;k<=5;k++) low.set(k,0,0,.15f*k-.61f);
    low.stamp=10;
    history.record({2,0,0,0},low);
    history.record({2.4f,0,0,0},pose);
    const float lowHead[]={0,0,.14f},oldPoint[]={2,0,.14f},newPoint[]={2.4f,0,.14f};
    assert(history.part(oldPoint,lowHead,1,100,&when)==9 && when.valid && when.stamp==10);
    const float upright[]={0,0,.6f},running[]={2.4f,0,.6f};
    assert(history.part(running,upright,2,300,&when)==9 && when.valid && when.stamp==55);
    pose.stamp=180;
    history.record({2.4f,0,0,0},pose);
    assert(history.part(running,upright,2,300,&when)==9 && !when.valid);
    assert(!history.part(running,upright,2,600,&when) && !when.valid);
    assert(history.part(newPoint,lowHead,1,200)!=9);
    // A stationary player ducks after a headshot, or stands up before
    // receiving a crouched headshot at what is now chest height.
    for (unsigned mode:{1u,2u}) {
        const Spawn root{2,0,0,0};
        for (bool ducked:{false,true}) {
            history.clear();
            auto first=ducked ? low : pose;
            auto second=ducked ? pose : low;
            first.stamp=100;
            second.stamp=220;
            const float offset[]={0,-.135f,ducked ? .14f : .6f};
            const float hit[]={2,-.135f,offset[2]};
            history.record(root,first);
            history.record(root,second);
            assert(history.part(hit,offset,mode,300,&when)==9 && when.valid && when.stamp==100);
            // Only the original timestamp puts this car in the shot path.
            cover.clear();
            cover.record({0,0,0,0},100);
            cover.record({5,0,0,0},220);
            assert(cover.cover(300,when,past) && past.x==0);
            first.stamp=280;
            history.record(root,first);
            assert(history.part(hit,offset,mode,300,&when)==9 && !when.valid);
            assert(!cover.cover(300,when,past));
            assert(!history.part(hit,offset,mode,700,&when) && !when.valid);
        }
    }
    // Two standing samples place the bullet on the right shin. After
    // ducking, the same point is inside the torso. The time is ambiguous.
    for (unsigned mode:{1u,2u}) {
        history.clear();
        auto standing=pose;
        standing.set(52,0,0,-.3f);
        standing.set(53,0,0,-.6f);
        const Spawn root{2,0,0,0};
        for (unsigned stamp:{100u,175u}) {
            standing.stamp=stamp;
            history.record(root,standing);
        }
        auto duck=low;
        duck.stamp=250;
        duck.set(2,0,0,-.4f);
        duck.set(3,0,0,-.3f);
        history.record(root,duck);
        const float point[]={2,-.085f,-.35f},rel[]={0,-.085f,-.35f};
        assert(duck.part(rel,250)==3);
        assert(history.part(point,rel,mode,300,&when)==8 && !when.valid);
    }
    // Fast targets cross more than two search radii between observations.
    history.clear();
    pose.stamp=0xfffffff0u;
    history.record({0,0,0,0},pose);
    pose.stamp=34;
    history.record({2,0,0,0},pose);
    const float midway[]={1,0,.6f};
    for (unsigned mode:{1u,2u}) {
        assert(history.part(midway,upright,mode,300,&when)==9);
        assert(when.valid && when.stamp==9);
    }
    cars.clear();
    cars.record({0,0,0,0},100);
    cars.record({2,0,0,0},150);
    float midOffset[]={0,0,.6f};
    assert(cars.local(midway,midOffset,300,2,&when) && when.valid && when.stamp==125);
    cars.clear();
    cars.record({0,0,0,0},100);
    cars.record({2,0,0,0},200);
    assert(!cars.local(midway,midOffset,300));
    cars.clear();
    cars.record({0,0,0,0},100);
    cars.record({20,0,0,0},150);
    assert(!cars.local(midway,midOffset,300));
    // An origin inside a limb hits immediately, even pointing away.
    float inside[]={.25f,.125f,.425f};
    distance=5;
    assert(pose.trace(inside,ray,distance)==6);
    assert(distance==0);
    float head[]={0,.05f,.6f};
    distance=5;
    assert(pose.trace(head,ray,distance)==9);
    assert(distance==0);
    // One millimetre on either side of the head silhouette at 250 m.
    float edge[]={-.134f,-250,.6f};
    distance=260;
    assert(pose.trace(edge,ray,distance)==9 && fabsf(distance-249.9836f)<.0002f);
    edge[0]=-.136f;
    distance=260;
    assert(!pose.trace(edge,ray,distance) && distance==260);
    // Slow lateral movement during a change of stance. The midpoint
    // head contact is at chest height in the later frame.
    for (unsigned mode:{1u,2u}) {
        history.clear();
        low.stamp=100;
        pose.stamp=150;
        history.record({0,0,0,0},low);
        history.record({.08f,0,0,0},pose);
        const float point[]={.04f,-.135f,.37f},offset[]={0,-.135f,.37f};
        assert(history.part(point,offset,mode,300,&when)==9 && when.valid && when.stamp==125);
    }
    // A raised forearm in front of the face must win over the head.
    pose.set(22,.1f,-.4f,.6f);
    pose.set(23,0,-.4f,.6f);
    float face[]={0,-1,.6f};
    distance=5;
    assert(pose.trace(face,ray,distance)==6);
    assert(hitPart(0,.6f,false)==9 && hitPart(0,.12f,true)==9);
    assert(hitPart(-.24f,.25f,false)==5 && hitPart(.24f,.25f,false)==6);
    assert(hitPart(-.1f,-.4f,false)==7 && hitPart(.1f,-.4f,false)==8);
    assert(hitPart(0,-.2f,false)==4 && hitPart(0,0,false)==3);
    g.riding=g.seat=0;
    for (uint8_t special : {1,2,3,4,5,6,7,8,10,11,12,20,21,22,23,24,25,68,0}) {
        send(88,&special,1);
        assert(g.action.special==special);
    }
    auto action=[&](uint8_t code) { send(88,&code,1); };
    action(11); action(13); assert(!g.action.special);
    action(25); action(13); assert(g.action.special==25);
    action(20); strcpy(g.action.name,"BAR:DNK_STNDM_LOOP");
    action(20); assert(*g.action.name);
    action(0);
    g.riding=17;
    for (int blocked:{11,20,21,22,23,68}) {
        action(blocked);
        assert(!g.action.special);
    }
    g.riding=0;
    uint8_t invalid=99;
    send(88,&invalid,1);
    assert(!g.action.special);
    // One streamed player firing a Colt at us. Check truncation, armour
    // absorption and suppression of duplicate bullet sequence numbers.
    g.peers[0].id=1; g.peerSlot[1]=1;
    g.id=0;
    g.settings.localChat=true; g.settings.chatRadius=5;
    g.footPoseValid=true; g.footPose={};
    uint8_t nearby[]={1,0,2,'h','i'};
    auto chatBefore=g.lines;
    g.peers[0].to.z=6;
    send(101,nearby,sizeof nearby);
    assert(g.lines==chatBefore);
    g.peers[0].to.z=5;
    send(101,nearby,sizeof nearby);
    assert(g.lines==chatBefore+1);
    g.peers[0].to.z=0; g.settings.localChat=false; g.footPoseValid=false;
    g.armour=5;
    uint8_t shot[48]={0,0,48,176,2,206,1,0,1};
    shot[47]=22;
    static unsigned seenEffects;
    seenEffects=0;
    g.shotEffect=[](int weapon,const float*,const float*,unsigned kind) {
        assert(weapon==22 && kind==1);
        ++seenEffects;
    };
    for (unsigned i=1;i<sizeof shot;i++) g.datagram(shot,i);
    assert(g.health==100 && g.armour==5 && !seenEffects);
    g.datagram(shot,sizeof shot);
    assert(seenEffects==1);
    g.datagram(shot,sizeof shot);
    assert(seenEffects==1);
    g.shotEffect=nullptr;
    assert(g.health==97 && !g.armour && g.lastAttacker==1);
    // Team zero is a real team. Individual peer changes must be immediate.
    uint8_t ownTeam[]={0,0,0},peerTeam[]={1,0,0};
    send(69,ownTeam,3); send(69,peerTeam,3);
    assert(g.team==0 && g.teammate(1) && !g.teammate(0));
    shot[1]=1;
    g.datagram(shot,sizeof shot);
    unsigned beforeTeam=io.sends;
    for (int weapon:{0,4,16,35}) {
        g.impact(1,0,weapon,15);
        g.impact(0,1,weapon,15);
    }
    assert(g.health==97 && io.sends==beforeTeam);
    peerTeam[2]=1; send(69,peerTeam,3);
    assert(!g.teammate(1));
    ownTeam[2]=peerTeam[2]=255;
    send(69,ownTeam,3); send(69,peerTeam,3);
    assert(!g.teammate(1));
    // Lose a packet, then deliver the vehicle hit twice and a stale shot.
    auto& target=g.cars[0];
    target.id=g.riding=17; g.carSlot[17]=1;
    target.model=560;
    ownTeam[2]=peerTeam[2]=0;
    send(69,ownTeam,3); send(69,peerTeam,3);
    shot[8]=2; shot[9]=17; shot[1]=2;
    g.datagram(shot,sizeof shot);
    assert(target.hp==1000 && g.protectedVehicle(17,1));
    g.vehicleFriendlyFire=true;
    assert(!g.protectedVehicle(17,1) && g.teammate(1));
    shot[8]=2; shot[9]=17;
    shot[1]=3;
    g.datagram(shot,sizeof shot);
    g.datagram(shot,sizeof shot);
    shot[1]=1;
    g.datagram(shot,sizeof shot);
    assert(target.hp==992 && target.hitBy==1 && target.hitWeapon==22 && g.health==97);
    g.seat=1;
    shot[1]=4;
    g.datagram(shot,sizeof shot);
    assert(target.hp==992);
    g.riding=g.seat=0;
    g.gear.give(22,5);
    g.gear.selected=22;
    const float point[3]{};
    g.settings.lagComp=0;
    const auto sentBefore=io.sends;
    g.shoot(-1,22,point,point);
    assert(io.sends==sentBefore);
    g.settings.lagComp=1;
    g.shoot(-1,22,point,point,target.id);
    ownTeam[2]=255;
    send(69,ownTeam,3);
    // Actor zero and player zero are independent. Reject truncated data and
    // stale updates after stream-out, including when a slot is reused.
    uint8_t actor[27]{};
    actor[2]=25;
    float hp=100;
    memcpy(actor+22,&hp,4);
    actor[2]=74;
    g.actorRpc(171,actor,sizeof actor);
    assert(!g.findActor(0));
    actor[2]=25;
    g.actorRpc(171,actor,26);
    assert(!g.findActor(0));
    g.actorRpc(171,actor,sizeof actor);
    assert(g.findActor(0) && g.findActor(0)->health==100);
    {
        auto* a=g.findActor(0);
        const unsigned initial=a->revision;
        uint8_t pose[26]={0,0,3,'P','E','D',9,'W','A','L','K','_','C','I','V','I'};
        const float blend=4;
        memcpy(pose+16,&blend,4);
        pose[20]=0xe0;
        send(173,pose,25);
        assert(!strcmp(a->action.name,"PED:WALK_CIVI") && a->action.loop);
        memcpy(pose+3,"Sex",3);
        send(173,pose,25);
        send(174,pose,3);
        assert(!strcmp(a->action.name,"PED:WALK_CIVI"));
        send(174,pose,2);
        assert(!a->action.name[0]);
        memcpy(pose+3,"PED",3);
        send(173,pose,25);
        uint8_t update[15]={};
        send(178,update,7);
        send(172,update,3);
        assert(g.findActor(0)==a && a->health==100);
        send(178,update,6);
        send(173,pose,25);
        assert(!a->health && !a->action.name[0]);
        memcpy(update+2,&hp,4);
        send(178,update,6);
        assert(a->health==100 && a->revision!=initial && !a->action.name[0]);
        send(176,update,15);
        assert(!a->pos.x);
        send(176,update,14);
        assert(a->pos.x==100);
        g.actorRpc(171,actor,sizeof actor);
        assert(!a->pos.x);
    }
    unsigned actorSends=io.sends;
    g.shoot(Session::ActorBase,22,point,point);
    assert(io.sends==actorSends+2);
    actor[26]=1;
    g.actorRpc(171,actor,sizeof actor);
    g.shoot(Session::ActorBase,22,point,point);
    assert(io.sends==actorSends+3);
    g.actorRpc(172,actor,2);
    g.actorRpc(176,actor,14);
    assert(!g.findActor(0));
    for (int i=0;i<=Session::MaxActors;i++) {
        actor[0]=i;
        g.actorRpc(171,actor,sizeof actor);
        assert(bool(g.findActor(i))==(i<Session::MaxActors));
    }
    actor[0]=1;
    g.actorRpc(172,actor,2);
    actor[0]=231; actor[1]=3;
    g.actorRpc(171,actor,sizeof actor);
    assert(g.findActor(999) && !g.findActor(1));
    assert(target.hp==984 && target.hitBy==0);
    g.riding=target.id;
    g.settings.lagComp=2;
    g.pastVehicle=[](unsigned id,const float* reported,float* local,unsigned mode,uint32_t,mp::ImpactTime&) {
        assert(mode==2);
        assert(id==17 && reported[0]==0 && local[0]==0);
        local[0]=.9f;
        return true;
    };
    g.tyreHit=[](Vehicle& v,const float* offset,bool local) {
        assert(!local && offset[0]==.9f);
        v.damage.tyres|=8;
        return true;
    };
    shot[1]=5;
    g.datagram(shot,sizeof shot);
    assert(target.hp==984 && (target.damage.tyres&8));
    g.tyreHit=nullptr;
    g.pastVehicle=nullptr;
    g.settings.lagComp=1;
    target.hp=4;
    shot[1]=6;
    g.datagram(shot,sizeof shot);
    assert(target.hp==1); // Fire owns the final transition.
    target.hp=0;
    shot[1]=7;
    g.datagram(shot,sizeof shot);
    assert(target.hp==0);
    g.riding=0;
    g.armour=25;
    g.impact(g.id,g.id,54,18,3);
    assert(g.health==79 && g.armour==25 && g.lastWeapon==54);
    for (int i=0;i<4;i++) g.impact(1,g.id,22,8.25f);
    assert(g.health==71 && g.armour==0);
    g.riding=3;
    g.settings.instagib=true;
    g.impact(1,g.id,22,8.25f);
    assert(g.dead() && !g.health && !g.armour && !g.riding && g.lastAttacker==1 && g.lastWeapon==22);
    auto sent=io.sends;
    g.impact(1,g.id,22,120);
    g.onFoot(1,2,3,0,0);
    g.accept();
    assert(io.sends==sent && g.phase==Phase::Playing);
    g.changeClassOnDeath();
    assert(g.choosingClass());
    g.leave();
    assert(g.lastAttacker<0 && !g.gearChanged);
#endif
}
void receiveWindowChecks() {
    using W=ReceiveWindow;
    const auto memory=mem::tagBytes(mem::TAG_WORLD);
    W window;
    uint8_t data[1024]{};
    // Interleave maximum messages on independent channels in reverse order.
    constexpr unsigned chunk=W::MessageBytes/W::Parts;
    for (unsigned part=W::Parts;part--;) for (unsigned group=0;group<W::Groups;group++) {
        W::Message result;
        W::Delivery packet{uint16_t(part),0,9,uint8_t(group)};
        data[0]=uint8_t(part);
        data[1]=uint8_t(group);
        auto receive=[&]() {
            return window.accept(packet,0,100-part,true,7,part,W::Parts,data,chunk,result);
        };
        if (part) {
            assert(receive()==W::Stored);
            assert(receive()==W::Stored);
            data[1]^=128;
            assert(receive()==W::Retry);
        } else {
            assert(receive()==W::Ready && result.size==W::MessageBytes);
            for (unsigned i=0;i<W::Parts;i++)
                assert(result.data[chunk*i]==i && result.data[chunk*i+1]==group);
        }
    }
    assert(mem::tagBytes(mem::TAG_WORLD)==memory);
    W::Message message;
    W::Delivery p{1,0,9,0};
    assert(window.accept(p,0,0,true,0,0,W::Parts+1,data,1,message)==W::Retry);
    assert(window.accept(p,0,0,true,0,2,2,data,1,message)==W::Retry);
    assert(window.accept(p,0,0,true,0,0,3,data,1,message)==W::Stored);
    assert(!window.expire(6000,1500));
    assert(window.accept(p,0,6000,true,0,1,3,data,1,message)==W::Stored);
    assert(!window.expire(13500,1500) && window.expire(13501,1500));
    window.reset();
    // Exercise byte pressure and arrival times at 16-bit wraparound.
    for (unsigned i=0;i<W::QueueBytes/sizeof data;i++) {
        p.index=uint16_t(i);
        assert(window.accept(p,65535,10+i,false,0,0,0,data,sizeof data,message)==W::Stored);
    }
    ++p.index;
    assert(window.accept(p,65535,1000,false,0,0,0,data,1,message)==W::Retry);
    assert(window.pop(0,0,7000,message) && message.since==10);
    assert(!window.expire(15000,600) && window.expire(15001,600));
    window.reset();
    assert(mem::tagBytes(mem::TAG_WORLD)==memory+sizeof data);
    puts("Receive window maximum messages, channels, duplicates, rollover, pressure and expiry OK");
}
// Build legacy datagrams independently of the receiver. Each invocation
// writes one message, optionally one half of a split RPC.
void orderingChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session session(io);
    session.join({},0);
    session.phase=Phase::Playing;
    unsigned serial=0;
    auto send=[&](unsigned rel,unsigned channel,unsigned index,unsigned value,int part=-1,uint8_t code=152) {
        uint8_t data[32]{};
        unsigned pos=0;
        auto bits=[&](unsigned value,unsigned width) {
            while (width--) {
                if ((value>>width)&1) data[pos/8]|=128>>(pos%8);
                ++pos;
            }
        };
        auto word=[&](unsigned value) { bits(value,8); bits(value>>8,8); };
        bits(0,1); word(++serial); bits(rel,4); bits(channel,5); word(index);
        bits(part>=0,1);
        if (part>=0) {
            word(111);
            bits(0xf0+part,8); bits(0xf2,8);
        }
        // StopObject has a 16-bit ID after a 12-bit compressed length.
        uint8_t rpc[]={20,code,0xf8,uint8_t(value),0,0};
        unsigned size=part<0 ? 4 : 2;
        if (code==122) {
            rpc[2]=0xe1;
            rpc[3]=(value&255)>>4;
            rpc[4]=(value<<4)|(value>>12);
            rpc[5]=value>>4;
            size=6;
        }
        bits(2,2); bits(size*8,8);
        unsigned offset=(pos+7)/8;
        memcpy(data+offset,rpc+(part==1 ? 2 : 0),size);
        session.datagram(data,offset+size);
    };
    send(9,0,2,4);
    send(9,0,2,7);
    send(9,1,1,5);
    send(9,0,1,3,1);
    send(9,1,0,2);
    assert(session.world.weather==5);
    send(9,0,0,1);
    assert(session.world.weather==1);
    send(9,0,1,3,0);
    assert(session.world.weather==4);
    send(9,0,1,9);
    assert(session.world.weather==4);
    send(7,0,6,10);
    send(10,0,5,11);
    assert(session.world.weather==10);
    send(9,0,3,12);
    assert(session.world.weather==12);
    send(9,1,2,3,-1,133);
    send(9,1,3,1,-1,111);
    send(9,1,4,1,-1,30);
    assert(session.world.wanted==3 && session.world.widescreen && session.world.ticking);
    send(9,1,5,255,-1,133);
    assert(session.world.wanted==6);
    // The stop arrives 250 ms into a 1 s move but its predecessor is
    // retransmitted only after the object reaches the destination.
    auto& scene=session.scene;
    uint8_t object[40]={1,0,200,4},move[42]={1};
    memset(object+35,255,4);
    float path[]={0,0,0,4,0,0,4,0,0,180};
    memcpy(move+2,path,sizeof path);
    scene.rpc(44,object,sizeof object,0);
    scene.rpc(99,move,sizeof move,0);
    auto& o=scene.objects[0];
    assert(scene.rpc(122,object,3,10) && o.duration);
    session.update(250);
    send(9,2,1,1,-1,122);
    session.update(1200);
    assert(!o.duration && o.pos[0]==4);
    send(9,2,0,6);
    assert(!o.duration && o.pos[0]==1 && fabsf(o.rot[2]-45)<.001f && scene.dirty);
    send(9,2,2,1,-1,122);
    assert(o.pos[0]==1 && fabsf(o.rot[2]-45)<.001f);
    scene.rpc(99,move,sizeof move,1200);
    session.update(1700);
    send(9,2,3,1,-1,122);
    session.update(2100);
    assert(!o.duration && o.pos[0]==2 && fabsf(o.rot[2]-112.5f)<.001f);
    // A delayed stop while editing must change the cancel pose, without
    // moving the preview or losing a material received in the meantime.
    scene.rpc(99,move,sizeof move,2100);
    session.update(2200);
    uint8_t editOne[]={0x80,0x80,0};
    auto direct=shortRpc(session);
    direct(117,editOne,sizeof editOne);
    assert(session.editor.mode==117);
    session.changeObject(1);
    const float previewX=o.pos[0];
    session.update(2350);
    send(9,2,5,1,-1,122);
    uint8_t paint[]={1,0,1,3,255,255,0,0,11,22,33,255};
    direct(84,paint,sizeof paint);
    session.update(3400);
    send(9,2,4,10);
    assert(session.editor.mode==117 && o.pos[0]==previewX);
    direct(28,nullptr,0);
    session.update(3500);
    assert(!session.editor.mode && !o.duration && !o.speed && o.pos[0]==1);
    assert(o.material[3] && scene.materials[o.material[3]-1].value.color==0xff21160b);
    puts("StopObject ordered delay, completion, duplicate, editor and normal stop OK");
    send(9,0,5,13);
    session.leave();
    session.join({},0);
    session.phase=Phase::Playing;
    send(9,0,0,6);
    assert(session.world.weather==6);
    assert(!session.world.wanted && !session.world.widescreen && !session.world.ticking);
    session.leave();
    // Only the missing final fragment may need a retransmission.
    for (bool dl:{false,true}) {
        Config cfg;
        cfg.dl=dl;
        session.join(cfg,0);
        session.phase=Phase::Playing;
        for (unsigned i=1;i<=ReceiveWindow::Slots;i++) send(9,0,i,3);
        const unsigned full=io.sends,late=ReceiveWindow::Slots+1;
        send(9,0,late,8,0);
        assert(io.sends==full+1);
        send(9,0,late,8,1);
        const unsigned deferred=serial;
        send(9,0,late+1,9);
        assert(session.live() && io.sends==full+1);
        send(9,1,0,7);
        assert(session.world.weather==7);
        send(9,0,0,1);
        assert(session.world.weather==3);
        const unsigned high=serial;
        serial=deferred-1;
        send(9,0,late,8,1);
        assert(session.world.weather==8);
        send(9,0,late+1,9);
        assert(session.world.weather==9);
        serial=high;
        session.leave();
    }
    puts("Ordered channels, 4057/4062 burst retry, split RPCs, stale sequences and reconnect OK");
    // A full 1000-player score reply exceeds the old 4096-byte RPC limit.
    session.join({},0);
    session.phase=Phase::Playing;
    session.id=999;
    unsigned before=io.sends;
    session.requestScores();
    session.requestScores();
    assert(io.sends==before+1);
    uint8_t scores[10006]={20,155};
    unsigned pos=16;
    auto put=[&](unsigned value,int width) {
        while (width--) {
            scores[pos/8]|=((value>>width)&1)<<(7-pos%8);
            ++pos;
        }
    };
    auto le=[&](unsigned v,int bytes) {
        while (bytes--) { put(v,8); v>>=8; }
    };
    put(2,2); le(80000,3);
    for (unsigned i=0;i<1000;i++) {
        le(i,2); le(0u-i,4); le(70000+i,4);
    }
    for (int part=9;part>=0;--part) {
        uint8_t packet[1100]{};
        unsigned bit=0;
        auto bits=[&](unsigned value,int width) {
            while (width--) {
                packet[bit/8]|=((value>>width)&1)<<(7-bit%8);
                ++bit;
            }
        };
        auto word=[&](unsigned v) { bits(v,8); bits(v>>8,8); };
        bits(0,1); word(part+1); bits(9,4); bits(0,5); word(0);
        bits(1,1); word(7); bits(0xf0+part,8); bits(0xfa,8);
        unsigned size=part==9 ? 1006 : 1000;
        bits(0,1); word(size*8);
        unsigned header=(bit+7)/8;
        memcpy(packet+header,scores+part*1000,size);
        session.datagram(packet,header+size);
    }
    assert(session.scores[999].known && session.scores[999].points==-999);
    assert(session.scores[999].pingMs==70999 && !session.scores[998].known);
    session.leave();
    assert(!session.scores[999].known);
    puts("Scoreboard full split reply, signed score, ping and request throttle OK");
#endif
}
void chatChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session session(io);
    session.join({},0);
    session.phase=Phase::Playing;
    const uint8_t join[]={0,0,50,116,20,137,229,128,80,0,0,0,0,0,0,52,166,246,80},chat[]={0,0,50,68,20,101,226,128,80,0,38,134,144},server[]={0,0,50,108,20,93,229,15,254,252,218,176,32,0,0,4,244,176};
    session.datagram(join,sizeof join);
    for (auto& score:session.scores) score.rgb=0x43b7de;
    for (unsigned n=1;n<sizeof chat;n++) session.datagram(chat,n);
    assert(!session.lines);
    session.datagram(chat,sizeof chat);
    session.datagram(server,sizeof server);
    assert(session.lines==2 && !strcmp(session.history[0].text,"Joe: hi"));
    const auto& message=session.history[0];
    assert(message.color==0x43b7de && message.count==1 &&
           message.changes[0].offset==5 && message.changes[0].rgb==0xffffff);
    assert(!strcmp(session.history[1].text,"OK") && session.history[1].color==0xabcdef);
    session.notice("{12Ab34}A{ff0000}B{000000}C{oops}");
    auto& line=session.history[2];
    assert(!strcmp(line.text,"ABC{oops}") && line.color==0x12ab34 && line.count==2);
    assert(line.changes[0].offset==1 && line.changes[0].rgb==0xff0000);
    assert(line.changes[1].offset==2 && line.changes[1].rgb==0);
    session.notice("\xcf\xf0{00ff00}\xe8");
    assert(!strcmp(session.history[3].text,"\xcf\xf0\xe8") && session.history[3].changes[0].offset==2);
    session.notice("first\tsecond\nthird");
    assert(!strcmp(session.history[4].text,"first second third"));
    assert(!session.chat("   ") && !session.chat("/"));
    auto expect=[&](const char* msg,std::initializer_list<uint8_t> frame) {
        assert(session.chat(msg));
        io.capture=true;
        session.update(1);
        io.capture=false;
        assert(io.n==int(frame.size()+1));
        unsigned i=0;
        for (auto byte:frame) {
            assert(io.reply[i+1]==uint8_t(encodeByte[byte]^((i&1) ? (7777^0xcc) : 0)));
            ++i;
        }
        io.n=0;
        session.leave();
        session.join({},0);
        session.phase=Phase::Playing;
    };
    expect("hi",{0,0,66,52,20,101,225,128,38,134,144});
    expect("\xcf\xf0",{0,0,66,52,20,101,225,128,44,255,0});
    expect("/help",{0,0,66,100,20,50,228,128,80,0,0,2,246,134,86,199,0});
    expect("/rcon players",{0,0,66,96,201,7,0,0,0,'p','l','a','y','e','r','s'});
    expect("  /RCON   LOGIN Case",{0,0,66,120,201,10,0,0,0,'l','o','g','i','n',' ','C','a','s','e'});
    assert(!Rcon("/rconhelp").command && !Rcon("/rcon loginx").password);
    assert(!session.chat("/rcon") && !session.chat("/rcon login  "));
    assert(!session.chat("/a\n/b"));
    for (int i=0;i<4;i++) assert(session.chat("/help"));
    assert(!session.chat("/overflow"));
    session.leave();
    assert(!session.lines && !session.chat("offline"));
    session.join({},0);
    session.phase=Phase::Joining;
    auto check=shortRpc(session);
    unsigned before=io.sends;
    uint8_t probe[10]={72,255,255,255,255,255,255,255,255};
    check(103,probe,8); check(103,probe,10);
    for (int type:{2,5,69,70,71,255}) {
        probe[0]=type;
        check(103,probe,9);
    }
    assert(io.sends==before);
    probe[0]=72;
    io.capture=true;
    check(103,probe,9);
    assert(io.sends==before+1 && io.n==15);
    const uint8_t header[]={0,0,66,76,20,103,227,4};
    for (unsigned i=0;i<sizeof header;i++)
        assert(io.reply[i+1]==uint8_t(encodeByte[header[i]]^((i&1) ? (7777^0xcc) : 0)));
    io.capture=false; io.n=0;
    session.leave();
    session.join({},0);
    session.phase=Phase::Playing;
    before=io.sends;
    probe[0]=2;
    check(103,probe,9); // No runtime bound.
    session.physicalFlags=[](uint32_t&){ return false; };
    check(103,probe,9); // Entity not ready.
    session.physicalFlags=[](uint32_t& flags){ flags=0x12345678; return true; };
    session.spectating=true;
    check(103,probe,9);
    session.spectating=false;
    check(103,probe,8); check(103,probe,10);
    for (int type:{5,69,70,71}) { probe[0]=type; check(103,probe,9); }
    assert(io.sends==before);
    io.capture=true;
    probe[0]=2;
    check(103,probe,9);
    // Compressed RPC size occupies twelve bits, followed by type,
    // the little-endian mask and a zero result byte.
    const uint8_t flagsFrame[]={0,0,66,76,20,103,227,0,0x27,0x85,0x63,0x41,0x20,0};
    assert(io.sends==before+1 && io.n==int(sizeof flagsFrame+1));
    for (unsigned i=0;i<sizeof flagsFrame;i++)
        assert(io.reply[i+1]==uint8_t(encodeByte[flagsFrame[i]]^((i&1) ? (7777^0xcc) : 0)));
    io.capture=false;
    session.leave();
#endif
}
void sessionChecks() {
    Fake socket;
    socket.game = true;
    Session session(socket);
    Config config;
    strcpy(config.nick, "?");
    session.join(config, 0);
    assert(!socket.opened && session.phase == Phase::Failed);
    session.join({}, 0);
    if (!socket.opened) {
        assert(!strcmp(session.error, "NEED OPEN.MP TABLES"));
        return;
    }
    assert(session.phase == Phase::Opening);
    const uint8_t full[] = {31};
    session.datagram(full, 1);
    assert(!socket.opened && !strcmp(session.error, "SERVER FULL"));
    session.join({}, 1000);
    const uint8_t reply[] = {25, 0};
    session.datagram(reply, 2);
    assert(session.phase == Phase::Connecting);
    const auto sends = socket.sends;
    session.update(1600);
    assert(socket.sends == sends + 1);
    session.update(12000);
    assert(!socket.opened && session.phase == Phase::Failed);
    session.leave();
    assert(session.phase == Phase::Idle);

    Config required;
    required.ompEncryption=true;
    unsigned time=0;
    auto receive=[&](std::initializer_list<uint8_t> bytes) {
        assert(bytes.size()<=sizeof socket.reply);
        memcpy(socket.reply,bytes.begin(),bytes.size());
        socket.n=int(bytes.size());
        session.update(++time);
    };
    const std::initializer_list<uint8_t> hello={94,0x70,0x6d,0x6f,0,0x78,0x56,0x34,0x12,4,1,0,0};
    const std::initializer_list<uint8_t> accepted={8,0x61,0x56};
    for (bool reorder:{false,true}) {
        session.join(required,time);
        receive(hello); // unsolicited, before cookie
        assert(!session.ompEncrypted());
        receive({26,13,37});
        receive(reorder ? accepted : hello);
        assert(!session.ompEncrypted() && session.phase==Phase::Opening);
        if (!reorder) {
            receive({0,0x61,0x56}); // bad checksum
            receive({25,0}); // unwrapped reply after negotiation
            assert(session.phase==Phase::Opening);
        }
        receive(reorder ? hello : accepted);
        assert(session.ompEncrypted() && session.phase==Phase::Connecting);
        session.leave();
        assert(!session.ompEncrypted());
    }
    session.join(required,time,"test");
    receive({26,13,37});
    const auto sentBeforeReply=socket.sends;
    receive({25,0});
    assert(session.phase==Phase::Failed && !session.ompEncrypted() && socket.sends==sentBeforeReply);
    session.join(required,time);
    receive({26,13,37});
    receive({94,0x70,0x6d,0x6f,0,0x78,0x56,0x34,0x12,5,1,0,0});
    assert(session.phase==Phase::Failed && !session.ompEncrypted());
    session.join(required,time);
    receive({26,13,37});
    receive(hello);
    session.update(time+=1001);
    assert(session.phase==Phase::Failed && !session.ompEncrypted());
    session.join({},time);
    receive({25,0});
    assert(session.phase==Phase::Connecting && !session.ompEncrypted());
    session.leave();
    puts("open.mp receive negotiation, reordered reply, integrity, reset and required mode OK");
}
} // namespace
// Run two instances against a local test server with nearby spawn points.
// Companion to PC_TEST_MP_CAR on the isolated loopback test mode.
static int interfaceTest() {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalInterface");
    strcpy(cfg.port,"17777");
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool list=false,input=false,selected=false,pickup=false;
    for (unsigned t=0;t<9000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            auto s=g.spawn;
            g.onFoot(s.x,s.y,s.z-.9f,0,0);
            if (g.pickups[0].id>=0) pickup=true;
            g.collect(s.x,s.y,s.z,false);
            if (g.dialog.id==42) {
                fprintf(stderr,"Dialog: %s [%s]\n",g.dialog.title,g.dialog.body);
                assert(g.dialog.rows==2 && !strcmp(g.dialog.line(2),"Second\t20"));
                g.navigate(1);
                g.respond(true,"");
                list=true;
            } else if (g.dialog.id==43) {
                assert(g.dialog.input());
                g.respond(true,"Tester");
                input=true;
            } else if (g.dialog.id==44) {
                assert(g.dialog.input());
                g.respond(false,"Draft");
            } else if (g.selecting && !selected) {
                assert(g.focus>=0 && !strcmp(g.labels[g.focus].text,"Select me"));
                assert(g.checkpoints[0].radius==2.5f && g.checkpoints[1].radius==3);
                g.respond(true,"");
                selected=true;
            }
            if (selected && !g.selecting && g.labels[0].id<0 && g.checkpoints[0].id<0 &&
                g.checkpoints[1].id<0 && pickup && g.pickups[0].id<0) break;
        }
        usleep(10000);
    }
    fprintf(stderr,"List %d input %d selected %d pickup %d dialog %d label %s\n",
            list,input,selected,pickup,g.dialog.id,g.labels[0].text);
    bool ok=list && input && selected && pickup && !g.selecting && g.labels[0].id<0 &&
            g.checkpoints[0].id<0 && g.checkpoints[1].id<0 && g.pickups[0].id<0;
    g.leave();
    return ok ? 0 : 1;
}
static int flightObserver(const char* port,bool heavy) {
    mp::Config cfg;
    strcpy(cfg.nick,heavy ? "LocalHeavy" : "LocalChute");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    unsigned seen=0;
    float start=0;
    const unsigned expected=heavy ? 55 : 15;
    for (unsigned t=0;t<25000 && g.live() && seen!=expected;t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            g.onFoot(s.x+3,s.y,s.z-.9f,0,0);
            if (heavy) {
                for (auto& r:g.peers) if (r.id>=0 && r.contact) {
                    if (r.contactWeapon>=35 && r.contactWeapon<=40)
                        seen|=1u<<(r.contactWeapon-35);
                    r.contact=false;
                }
                usleep(10000);
                continue;
            }
            for (const auto& r:g.peers) if (r.id>=0 && r.to.z>30) {
                if (r.animation==958) { seen|=1; start=r.to.z; }
                if (r.weapon!=46) continue;
                if (r.animation==971) seen|=2;
                if (r.animation==965 && r.to.z<start-3) seen|=4;
                if (r.animation==976) seen|=8;
            }
        }
        usleep(10000);
    }
    g.leave();
    printf("Remote %s mask %u/%u\n",heavy ? "heavy weapons" : "parachute",seen,expected);
    return seen==expected ? 0 : 1;
}
static int avatarObserver(bool extras) {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalSkins");
    strcpy(cfg.port,"17779");
    mp::Session g(mp::udp());
    g.join(cfg,0);
    unsigned labels=0, changes=0;
    unsigned expected=(extras ? 0xc003ff : 63) | 0x3ffc00;
    for (unsigned t=0;t<75000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            g.onFoot(s.x+3,s.y+2,s.z-.9f,0,0);
            for (unsigned i=0;i<g.text3d.size();++i) {
                const auto& l=g.text3d[i];
                if (l.player==g.id && !strcmp(l.text,"Skin 285")) labels|=1;
                if (l.vehicle!=65535 && !strcmp(l.text,"Sultan")) labels|=2;
                if (l.los && strstr(l.text,"Los Santos")) labels|=4;
            }
            for (auto& r:g.peers) if (r.id>=0) {
                if (r.to.skin==285 && !r.weapon) {
                    if (r.action.special==1 && r.animation==1274) changes|=1u<<20;
                    if (r.action.special==1 && r.animation==1216) changes|=1u<<21;
                    if (r.animation>=1195 && r.animation<=1197) changes|=1u<<(14+r.animation-1195);
                    if (r.animation==1231) changes|=1u<<17;
                    if (r.animation==1246) changes|=1u<<18;
                    if (r.animation==1266) changes|=1u<<19;
                    if (r.animation==1142) changes|=1024;
                    if (r.animation>=1136 && r.animation<=1138) changes|=2048u<<(r.animation-1136);
                }
                if (r.to.skin==287) changes|=1;
                if ((changes&1) && !r.to.skin) changes|=2;
                if (strstr(r.action.name,"DNCE_M_A")) changes|=4;
                if (strstr(r.action.name,"WAVE_LOOP")) changes|=8;
                if (r.action.special==10 && !*r.action.name) changes|=16;
                if (r.action.special==11) changes|=32;
                if (extras && (changes&32)) {
                    assert(r.action.special!=13);
                    if (!r.action.special) changes|=1u<<22;
                    if ((changes&(1u<<22)) && r.action.special==25) changes|=1u<<23;
                }
                if (extras && !r.weapon) {
                    if (r.action.special==20 && !*r.action.name) changes|=64;
                    if (r.action.special==20 && strstr(r.action.name,"DNK_STNDF_LOOP")) changes|=128;
                    if (r.action.special==22 && strstr(r.action.name,"DNK_STNDM_LOOP")) changes|=256;
                    if (r.action.special==21 && strstr(r.action.name,"SMKCIG_PRTL")) changes|=512;
                }
            }
            if (labels==7 && changes==expected) break;
        }
        usleep(10000);
    }
    printf("Avatar observer labels=%u changes=%u\n",labels,changes);
    g.leave();
    return labels==7 && changes==expected ? 0 : 1;
}
static int vehicleObserver(const char* relay=nullptr,const char* port="17777") {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalTraffic");
    if (relay) {
        if (strcmp(relay,"127.0.0.2") && strcmp(relay,"127.0.0.3")) return 2;
        strcpy(cfg.ip,relay);
    }
    if (strlen(port)>=sizeof cfg.port) return 2;
    strcpy(cfg.port,port);
    if (!cfg.valid()) return 2;
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool loose=false,towed=false,entering=false,exiting=false;
    unsigned seats=0;
    int boarded=-1;
    bool ready=false;
    for (unsigned t=0;t<65000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            if (!ready) {
                fprintf(stderr,"Network spawn observer\n");
                ready=true;
            }
            g.onFoot(s.x+15,s.y,s.z-.9f,0,0);
            for (auto& r:g.peers) if (r.id>=0) {
                if (r.car==3) seats|=1u<<r.seat;
                // A newer foot snapshot can overtake RPC 154 or clear
                // the door task within the same receive batch. Verify
                // the same player actually transitions back to on-foot.
                if (r.car) boarded=r.id;
                if (r.id==boarded && !r.car && r.synced && r.health>0) exiting=true;
                if (r.door.vehicle && !r.door.exiting) entering=true;
            }
            if (auto* v=g.vehicle(4)) loose|=v->receivedMotion;
            if (auto* v=g.vehicle(6)) towed|=v->loose;
            if (loose && towed && seats==15) break;
        }
        usleep(10000);
    }
    printf("Vehicle observer seats=%u loose=%d trailer=%d entry=%d exit=%d\n",seats,loose,towed,entering,exiting);
    g.leave();
    return seats==15 && loose && towed && entering && exiting ? 0 : 1;
}
static int chatBurst(const char* port,bool outbound=false) {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalChat");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool requested=false;
    unsigned seen=0;
    for (unsigned t=0;t<6000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            if (!requested) {
                if (outbound) {
                    for (int i=0;i<100;i++) g.clickMap(i,-1234,12);
                    requested=true;
                } else requested=g.chat("/burst");
                seen=g.lines;
            }
            g.onFoot(g.spawn.x,g.spawn.y,g.spawn.z-.9f,0,0);
            if (outbound && g.lines>seen) {
                for (;seen<g.lines;seen++) {
                    if (strcmp(g.history[seen%mp::Session::History].text,"100 unique map clicks")) continue;
                    g.leave();
                    puts("Server confirmed 100 unique map RPCs");
                    return 0;
                }
            }
            if (!outbound && g.lines>=seen+16) {
                for (unsigned i=0;i<16;i++) {
                    char expected[40];
                    snprintf(expected,sizeof expected,"Message %u / 16",16-i);
                    assert(!strcmp(g.history[(g.lines-1-i)%mp::Session::History].text,expected));
                }
                g.leave();
                puts("All 16 chat messages arrived in order");
                return 0;
            }
        }
        usleep(10000);
    }
    g.leave();
    return 1;
}
static int spectated(const char* port,bool physics=false) {
    mp::Config cfg;
    strcpy(cfg.nick,physics ? "PhysicsObserver" : "WatchTarget");
    bool station=false,forward=false;
    bool moved=false;
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    mp::Session g(mp::udp());
    g.join(cfg,0,getenv("PC_TEST_LOCKED") ? "Test 42!" : "");
    for (unsigned t=0;t<60000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            if (station) {
                g.onFoot(2249,-1559.95f,19,0,0);
                for (const auto& train:g.cars) if (train.model==538 && train.driverId!=65535) {
                    float speed;
                    memcpy(&speed,&train.thrustOrTrainSpeed,4);
                    if (speed>.01f && train.pos.y< -1600) forward=true;
                    if (forward && speed<-.001f) {
                        assert(g.vehicle(train.id+3) && g.vehicle(train.id+3)->trainHead==train.id);
                        puts("Train teleport, forward and reverse sync OK");
                        g.leave();
                        return 0;
                    }
                }
            } else g.onFoot(g.spawn.x+10,g.spawn.y+float(t%6000)*.001f,g.spawn.z-.9f,0,1);
            if (physics) {
                const auto* car=g.vehicle(1);
                assert(!g.world.ghost);
                if (car) {
                    assert(!car->objective && car->locked!=1);
                    if (car->driverId!=65535 && fabsf(car->pos.x-2493)<.3f &&
                        fabsf(car->pos.y+1664)<.3f) {
                        if (!station && moved && cosf(car->pos.angle*.01745329252f)<-.99f) {
                            puts("Remote driver, teleport, rotation and per-player isolation OK");
                            station=g.chat("/station");
                        }
                        moved=true;
                    }
                }
            }
        }
        usleep(10000);
    }
    g.leave();
    return physics ? 1 : 0;
}
// Keep the real UDP endpoint and perturb only the driver's sync traffic.
// Connection setup and the shooter's single bullet are left intact.
struct LossyDrive : Transport {
    bool driving=false;
    unsigned sent=0,dropped=0;
    bool open(const char* host,uint16_t port) override { return udp().open(host,port); }
    void close() override { udp().close(); }
    int receive(uint8_t* data,unsigned cap) override { return udp().receive(data,cap); }
    bool send(const uint8_t* data,unsigned size) override {
        if (driving) {
            ++sent;
            if (!(sent%5)) { ++dropped; return true; }
            usleep(sent%2 ? 10000 : 25000);
        }
        return udp().send(data,size);
    }
};
// Two independent Linux clients on the visibility server. Both start on
// team 0, then only the shooter changes team while both remain streamed.
static int teamTest(const char* port,bool shooter) {
    Config cfg;
    strcpy(cfg.nick,shooter ? "TeamShooter" : "TeamTarget");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    Session g(udp());
    g.join(cfg,0);
    bool requested=false,changed=false,passed=false;
    unsigned together=0,last=0,hits=0;
    for (unsigned t=0;t<10000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==Phase::Selecting) g.accept();
        if (g.phase==Phase::Playing) {
            if (!requested) { g.chat("/teamtest"); requested=true; }
            const auto& s=g.spawn;
            g.onFoot(s.x+(shooter ? 2 : 0),s.y,s.z-.9f,0,0);
            for (auto& r:g.peers) if (r.id>=0 && r.synced &&
                !strcmp(g.nickname(r.id),shooter ? "TeamTarget" : "TeamShooter")) {
                if (g.team==0 && g.teammate(r.id)) {
                    if (g.health!=100) { g.leave(); return 1; }
                    if (!together) together=t;
                    if (shooter && !changed && t-together>1000) {
                        g.chat("/teamtest"); changed=true;
                    }
                }
                if (!together) continue;
                if (!shooter && r.team==1 && g.health<100) passed=true;
                if (shooter && t-last>240 && (!changed || g.team==1)) {
                    float a[]={s.x+2,s.y,s.z},b[]={r.to.x,r.to.y,r.to.z};
                    g.gear.selected=22;
                    g.shoot(r.id,22,a,b);
                    last=t;
                    if (g.team==1) ++hits;
                }
            }
        }
        if (shooter && hits && t-together>2000) passed=true;
        if (passed) break;
        usleep(10000);
    }
    printf("%s team=%u health=%d sameSince=%u vehicleFF=%d %s\n",cfg.nick,g.team,int(g.health),together,g.vehicleFriendlyFire,passed ? "OK" : "FAILED");
    g.leave();
    return passed ? 0 : 1;
}
static int vehicleHitTest(const char* port,bool driver) {
    Config cfg;
    strcpy(cfg.nick,driver ? "CarDriver" : "CarShooter");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    LossyDrive network;
    Session g(network);
    g.join(cfg,0);
    bool fired=false,passed=false;
    const char* mode=getenv("PC_TEST_TEAM_FF");
    const bool protectedCar=mode && !atoi(mode);
    bool teammateSeen=false;
    unsigned confirmed=0,probes=0,lastSample=0;
    for (unsigned t=0;t<12000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==Phase::Selecting) g.accept();
        if (g.phase==Phase::Playing) {
            auto* v=g.vehicle(1);
            if (mode) {
                assert(g.team==0 && g.vehicleFriendlyFire==bool(atoi(mode)));
                for (const auto& peer:g.peers) if (peer.id>=0 && g.teammate(peer.id)) teammateSeen=true;
                if (protectedCar && t>3200 && v) {
                    passed=teammateSeen && (driver ? g.riding==1 : fired) && v->hp==1000;
                    break;
                }
            }
            if (driver && v) {
                if (!g.riding && g.startBoard(1,0)) g.finishBoard();
                if (g.riding && (t%250==0 || t%250==70 || t%250==200)) {
                    const float velocity[3]={0,1,0};
                    auto pos=v->pos;
                    pos.y+=.08f;
                    network.driving=true;
                    g.drive(pos,velocity,v->hp,0,0);
                    network.driving=false;
                }
                if (v->hp==992 && v->hitWeapon==22 && !confirmed) confirmed=t;
                if (confirmed && t-confirmed>800) { passed=v->hp==992; break; }
            } else {
                g.onFoot(g.spawn.x-4,g.spawn.y,g.spawn.z-.9f,0,0);
                if (v) v->correction=false; // The renderer consumes the stream-in correction.
                if (v && v->driverId!=65535 && lastSample!=v->updated) {
                    // Exercise the actual decoded velocity after drops and jitter.
                    lastSample=v->updated;
                    auto gap=v->predicted(lastSample+100);
                    auto held=v->predicted(lastSample+700);
                    assert(fabsf(gap.y-v->pos.y-.1f)<.001f && fabsf(gap.x-v->pos.x)<.001f);
                    assert(fabsf(held.y-v->pos.y-.15f)<.001f);
                    ++probes;
                }
                if (!driver && v && !fired && t>1200 && g.driven(1) && g.gear.has(22)) {
                    float a[]={g.spawn.x-4,g.spawn.y,g.spawn.z},b[]={v->pos.x,v->pos.y,v->pos.z};
                    g.gear.selected=22;
                    g.shoot(-1,22,a,b,1);
                    fired=true;
                }
                if (fired && v && v->hp==992) { passed=true; break; }
            }
        }
        usleep(10000);
    }
    auto* v=g.vehicle(1);
    if (driver) {
        printf("Dropped %u of %u driver datagrams\n",network.dropped,network.sent);
        passed=passed && network.dropped>0;
    }
    if (!driver) {
        printf("Verified %u received driver snapshots under loss and jitter\n",probes);
        passed=passed && probes>1;
    }
    if (mode && !teammateSeen) passed=false;
    printf("%s vehicle hp=%d team=%u vehicleFF=%d %s\n",cfg.nick,v ? int(v->hp) : -1,g.team,g.vehicleFriendlyFire,passed ? "OK" : "FAILED");
    g.leave();
    return passed ? 0 : 1;
}
static int platformObserver(const char* port) {
    mp::Config cfg;
    strcpy(cfg.nick,"PlatformObserver");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool seen=false,rotated=false;
    for (unsigned t=0;t<60000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            g.onFoot(2497,-1665,12.35f,0,0);
            for (auto& r:g.peers) if (r.id>=0 && !strcmp(g.nickname(r.id),"LocalDrive")) {
                if (r.surf.object) {
                    assert(!r.surf.vehicle && g.scene.findSlot(r.surf.object)>=0);
                    assert(fabsf(hypotf(r.surf.offset[0],r.surf.offset[1])-.2f)<.05f);
                    assert(r.surf.offset[2]>.9f && r.surf.offset[2]<2);
                    seen=true;
                    assert(fabsf(r.surf.offset[0]-.2f)<.04f && fabsf(r.surf.offset[1])<.04f);
                    const auto& obj=g.scene.objects[g.scene.findSlot(r.surf.object)];
                    scm::ObjectPose pose{};
                    memcpy(pose.pos,obj.pos,sizeof pose.pos);
                    pose.rotate(obj.rot[0],obj.rot[1],obj.rot[2]);
                    float x,y,z;
                    mp_game::supportPoint(pose,r.surf.offset,x,y,z);
                    rotated|=obj.rot[2]>25 && y-obj.pos[1]>.06f;
                } else if (seen && rotated) {
                    puts("Platform observer received object ID, stable local offset, rotation and detach");
                    g.leave();
                    return 0;
                }
            }
        }
        usleep(10000);
    }
    fprintf(stderr,"Platform timeout seen=%d rotated=%d\n",seen,rotated);
    return 1;
}
static int surfDriver(const char* port) {
    mp::Config cfg;
    strcpy(cfg.nick,"SurfDriver");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool seen=false,shot=false;
    for (unsigned t=0;t<60000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        auto* v=g.vehicle(1);
        if (!v && g.phase==mp::Phase::Playing)
            g.onFoot(g.spawn.x+5,g.spawn.y,g.spawn.z-.9f,0,0);
        if (g.phase==mp::Phase::Playing && v) {
            if (!g.riding && g.startBoard(1,0)) g.finishBoard();
            if (g.riding) {
                float velocity[3]={0,seen ? 2.f : 0.f,0};
                auto pos=v->pos;
                if (seen) pos.y+=.02f;
                g.drive(pos,velocity,1000,0,0);
            }
            for (auto& r:g.peers) if (r.id>=0 && !strcmp(g.nickname(r.id),"LocalDrive")) {
                if (r.surf.vehicle==1) {
                    if (!seen) fprintf(stderr,"Surf offsets %.2f %.2f %.2f\n",r.surf.offset[0],r.surf.offset[1],r.surf.offset[2]);
                    seen=true;
                    shot|=r.fired && r.weapon==22;
                } else if (seen && shot) {
                    puts("Passenger on roof, shooting and detachment received");
                    g.leave();
                    return 0;
                }
            }
        }
        usleep(10000);
    }
    fprintf(stderr,"Surf timeout seen=%d shot=%d\n",seen,shot);
    return 1;
}
static int driveByObserver(const char* port) {
    mp::Config cfg;
    strcpy(cfg.nick,"DriveObserver");
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    if (!cfg.valid()) return 1;
    mp::Session g(mp::udp());
    g.join(cfg,0);
    unsigned aimed=0,fired=0,keys=0;
    for (unsigned t=0;t<90000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            g.onFoot(s.x+20,s.y,s.z-.9f,0,0);
            for (auto& r:g.peers) {
                if (r.id<0 || !r.car || r.weapon!=28 || strcmp(g.nickname(r.id),"LocalDrive")) continue;
                unsigned bit=r.seat ? 2 : 1;
                if (r.aiming && r.hasAim && t-r.aimTime<500) aimed|=bit;
                if (r.attacking) keys|=bit;
                if (r.fired) { fired|=bit; r.fired=false; }
            }
            if (aimed==3 && keys==3 && fired==3) break;
        }
        usleep(10000);
    }
    printf("Drive-by masks (driver 1, passenger 2): aim=%u keys=%u bullets=%u\n",aimed,keys,fired);
    g.leave();
    return aimed==3 && keys==3 && fired==3 ? 0 : 1;
}
static int observeTest() {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalObserver");
    strcpy(cfg.port,"17777");
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool knife=false,grenade=false,driver=false,passenger=false,blade=false,wind=false,thrown=false;
    unsigned releases=0;
    for (unsigned t=0;t<18000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            if (knife && !grenade) {
                float eye[]={s.x,s.y+1,s.z+.35f};
                g.aim(true,false,eye,3.14159265f,1.5f,1,false);
            }
            g.onFoot(s.x,s.y+1,s.z-.9f,3.14159265f,0);
            for (auto& r:g.peers) if (r.id>=0 && !strcmp(g.nickname(r.id),"LocalDrive")) {
                blade|=r.animation==749;
                wind|=r.animation==644;
                thrown|=r.animation==645;
                if (r.contact) {
                    if (r.contactWeapon==16) ++releases;
                    // Return a punch and throw downwards to exercise the
                    // other client's receive path on the isolated fixture.
                    if (!knife && r.weapon==4) {
                        g.gear.selected=0;
                        g.attack();
                    }
                    if (!grenade && r.weapon==16 && g.gear.has(16)) {
                        float eye[]={s.x,s.y+1,s.z+.35f};
                        g.gear.selected=16;
                        g.aim(true,true,eye,3.14159265f,1.5f,1,false);
                    }
                    knife|=r.weapon==4;
                    grenade|=r.weapon==16;
                    r.contact=false;
                }
                if (r.car && g.vehicle(r.car)) {
                    driver|=!r.seat && r.speed>0;
                    passenger|=r.seat==1;
                }
            }
        }
        if (passenger) break;
        usleep(10000);
    }
    if (getenv("PC_TEST_CORRECTIONS")) {
        int complete=0;
        for (auto& s:g.shots) if (s.serial && s.tick==150) ++complete;
        printf("Server projectile corrections active=%d complete=%d\n",g.projectiles,complete);
        if (!g.projectiles || complete!=2) return 1;
    }
    printf("Observer knife=%d grenade=%d driver=%d passenger=%d\n",knife,grenade,driver,passenger);
    g.leave();
    printf("Animation sync knife=%d windup=%d throw=%d\n",blade,wind,thrown);
    printf("Grenade releases %u\n",releases);
    return knife && grenade && driver && passenger && blade && wind && thrown && releases==1 ? 0 : 1;
}
static int peerTest(const char* nick) {
    mp::Config cfg;
    snprintf(cfg.nick,sizeof cfg.nick,"%s",nick);
    mp::Session game(mp::udp());
    game.join(cfg,0);
    unsigned updates=0;
    for (unsigned t=0;t<9000 && game.live();t+=10) {
        game.update(t);
        if (game.phase==mp::Phase::Selecting) game.accept();
        if (game.phase==mp::Phase::Playing) {
            const auto& s=game.spawn;
            game.onFoot(s.x+float(t%1000)*.001f,s.y,s.z-.9f,0,1);
            for (auto& peer:game.peers) if (peer.synced && peer.time==t) {
                if (!updates) printf("%s saw player %d skin %u at %.2f %.2f %.2f\n",
                    nick,peer.id,peer.to.skin,peer.to.x,peer.to.y,peer.to.z);
                updates++;
            }
            if (updates>=10 && t>=4500) break;
        }
        usleep(10000);
    }
    printf("%s phase %d id %u updates %u %s\n",nick,int(game.phase),game.id,updates,game.error);
    game.leave();
    return updates>=2 ? 0 : 1;
}
// Optional pair test for the local Gun Game fixture. Only fire at the
// companion test client, never at unrelated players on the server.
static int combatTest(bool shooter) {
    mp::Config cfg;
    if (const char* port=getenv("PC_TEST_COMBAT_PORT")) snprintf(cfg.port,sizeof cfg.port,"%s",port);
    strcpy(cfg.nick,shooter ? "LocalShooter" : "LocalTarget");
    mp::Session g(mp::udp());
    g.join(cfg,0);
    unsigned spawns=0,shots=0,last=0;
    int old=-1;
    bool hit=false;
    for (unsigned t=0;t<35000 && g.live();t+=10) {
        g.update(t);
        if (!spawns && g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            if (g.dead() && g.spectating) g.spectatorSync(g.spawn,16);
            if (g.respawned) { g.respawned=false; ++spawns; }
            if (old!=g.health) {
                printf("%s hp=%d weapon=%d spawn=%u\n",cfg.nick,int(g.health),g.gear.selected,spawns);
                if (g.health<100) hit=true;
                old=g.health;
            }
            auto& s=g.spawn;
            g.onFoot(s.x,s.y,s.z-.9f,0,0);
            if (shooter && g.gear.selected==22 && t>1500 && t-last>=350) {
                for (auto& r:g.peers) if (r.id>=0 && r.synced && r.health>0 &&
                    !strcmp(g.nickname(r.id),"LocalTarget")) {
                    float a[]={s.x,s.y,s.z+.2f},b[]={r.to.x,r.to.y,r.to.z};
                    g.aim(true,true,a,0,0,17-int(shots%17),false);
                    g.shoot(r.id,22,a,b);
                    g.gear.setAmmo(22,g.gear.ammo(22)-1);
                    last=t;
                    ++shots;
                    break;
                }
            }
            if (shooter ? (shots && g.gear.selected==23) : (spawns>=4 && g.gear.selected==22)) break;
        }
        usleep(10000);
    }
    printf("%s %u shots, %u spawns, weapon %d, %s\n",cfg.nick,shots,spawns,g.gear.selected,g.error);
    bool ok=shooter ? shots && g.gear.selected==23 : spawns>=4 && hit;
    g.leave();
    return ok ? 0 : 1;
}
static void seatChecks() {
    Fake socket;
    Session g(socket);
    g.phase=Phase::Playing;
    socket.opened=socket.game=true;
    auto& car=g.cars[0];
    car.id=9; g.carSlot[9]=1;
    car.model=560;
    auto& r=g.peers[0];
    r.id=2; g.peerSlot[2]=1;
    r.health=100;
    r.car=9;
    r.seat=1;
    car.hp=1000;
    g.spectating=true;
    g.health=100;
    g.impact(2,g.id,22,25);
    assert(!g.startBoard(9,0) && g.health==100 && socket.sends==0);
    g.spectating=false;
    assert(!g.startBoard(9,1));
    r.car=0;
    r.door={9,0,0,false,false};
    assert(!g.startBoard(9,0)); // Earlier approach wins even against a lower ID.
    r.door.start=uint32_t(0)-6001;
    assert(g.canBoard(9,0));
    r.door={};
    g.id=3;
    assert(g.startBoard(9,1));
    r.door={9,1,0,false,false};
    assert(!g.finishBoard() && !g.riding); // Overlapping RPC 26, peer 2 wins.
    g.id=0;
    r.door={};
    assert(g.startBoard(9,0));
    r.door={9,0,0,false,false};
    assert(g.finishBoard() && g.riding==9);
    r.door={9,1,0,false,false};
    assert(g.switchSeat() && g.seat==2);
    g.exitCar();
    r.door={};
    r.car=9;
    car.locked=1;
    assert(!g.startBoard(9,0) && !g.startBoard(9,2));
    car.locked=0;
    assert(g.startBoard(9,0) && !g.riding && g.boarding==9);
    r.seat=0;
    assert(!g.finishBoard() && !g.riding && !g.boarding);
    assert(!g.startBoard(9,0) && !g.startBoard(9,0,3));
    car.locked=1;
    assert(!g.startBoard(9,0,2));
    car.locked=0;
    assert(g.startBoard(9,0,2) && !g.finishBoard() && !g.riding);
    r.seat=1;
    assert(g.startBoard(9,0) && g.finishBoard() && g.riding==9 && !g.boarding);
    assert(g.switchSeat() && g.seat==2);
    g.action.special=24;
    assert(!g.switchSeat() && g.seat==2);
    g.action.special=0;
    g.controllable=false;
    assert(!g.switchSeat() && g.seat==2);
    g.controllable=true;
    assert(g.switchSeat() && g.seat==3);
    assert(g.switchSeat() && g.seat==0);
    car.model=411;
    assert(!g.switchSeat() && !g.seat);
    for (unsigned model:{431u,437u,449u,483u,409u}) {
        car.model=model;
        unsigned last=model==483 ? 2 : model==409 ? 3 : model==449 ? 5 : 8;
        assert(car.passengers()==last);
        g.seat=last-1;
        assert(g.switchSeat() && g.seat==last);
        assert(g.switchSeat() && !g.seat);
    }
    // A missing 20 Hz packet and jitter, then a longer outage and teleport.
    car.velocity[0]=20;
    car.updated=100;
    for (unsigned age:{16u,43u,74u,117u,149u,230u,500u}) {
        float expected=age<150 ? age*.02f : 3.f;
        assert(fabsf(car.predicted(100+age).x-expected)<.001f);
    }
    car.correction=true;
    assert(car.predicted(250).x==0);
    car.model=481;
    assert(!car.passengers() && !g.switchSeat());
    g.cars[1].id=10; g.carSlot[10]=2;
    assert(!g.hitch(9,9) && g.hitch(9,10));
    assert(!g.hitch(10,9) && car.trailer==10);
    assert(g.hitch(9,0) && !car.trailer);
}
// Run two clients against mp_actors.pwn. The sender never sees its own bubble.
static int hudPeer(const char* port,bool sender) {
    mp::Session g(mp::udp());
    mp::Config cfg;
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    strcpy(cfg.nick,sender ? "HudSender" : "HudObserver");
    g.join(cfg,0);
    bool sent=false,requested=false,bubble=false,icons=false,banner=false,sound=false,cleared=false;
    unsigned since=0;
    for (unsigned t=0;t<15000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            const auto& s=g.spawn;
            g.onFoot(s.x+(sender ? 2.f : 0.f),s.y,s.z-.9f,0,0);
            for (const auto& r:g.peers) if (r.id>=0 && r.synced) {
                if (sender && !sent) {
                    sent=g.chat("/bubble");
                    since=t;
                }
                if (!sender && !strcmp(r.bubble.text,"Hello {50FF99}world!") && r.bubble.range==35) {
                    bubble=true;
                }
            }
            if (sender) {
                if (sent && !requested && t-since>=400) requested=g.chat("/hudtest");
                for (unsigned i=0;i<g.soundCount;i++) sound|=g.sounds[i].event==1057;
                g.soundCount=0;
                banner|=strstr(g.banners[4].text,"Ready")!=nullptr;
                if (!icons && g.icons[99].sprite==35 && g.icons[98].rgba==0x00ff00ff)
                    icons=g.chat("/clearicons");
                cleared=icons && g.icons[99].sprite<0 && g.icons[98].sprite<0;
                if (cleared && sound && banner && t-since>1500) break;
            } else if (bubble) break;
        }
        usleep(10000);
    }
    printf("HUD peer %s bubble=%d icons=%d cleared=%d banner=%d sound=%d\n",
        cfg.nick,bubble,icons,cleared,banner,sound);
    g.leave();
    return (sender ? cleared && sound && banner : bubble) ? 0 : 1;
}
static void audioStreamChecks() {
    mp::Session g(mp::udp());
    const char* url="https://example.org:8443/live.mp3";
    auto play=[&](const char* path,float range=20,int trim=0) {
        uint8_t packet[274]{};
        packet[0]=uint8_t(strlen(path));
        memcpy(packet+1,path,packet[0]);
        memcpy(packet+13+packet[0],&range,4);
        packet[17+packet[0]]=1;
        assert(g.interfaceRpc(41,packet,18+packet[0]-trim));
    };
    play(url);
    assert(g.stream.ask && !strcmp(g.stream.origin,"https://example.org:8443"));
    g.answerAudio(true);
    assert(!g.stream.ask && g.stream.spatial && g.stream.range==20);
    play("file:///tmp/a.mp3");
    play("http://user@example.org/song");
    play("https://example.org:65536/a");
    play("http://example.org/b",NAN);
    play("http://example.org/b",20,1);
    assert(!strcmp(g.stream.url,url) && !g.stream.ask);
    assert(g.interfaceRpc(42,nullptr,0) && !g.stream.url[0] && g.stream.changed);
    play("https://example.org:8443/other");
    assert(!g.stream.ask && g.stream.url[0]);
    play("https://example.org/other");
    assert(g.stream.ask);
    g.answerAudio(false);
    play(url);
    assert(!g.stream.url[0]);
    g.leave();
    play(url);
    assert(g.stream.ask);
}

static void serverHudChecks() {
    mp::Session g(mp::udp());
    g.update(0xfffffff0u);
    uint8_t p[24]={99};
    auto put=[&](int i,float f) { memcpy(p+i,&f,4); };
    put(1,12); put(5,-5); put(9,60); p[13]=35; p[14]=255; p[17]=0xaa; p[18]=3;
    auto& icon=g.icons[99];
    assert(g.interfaceRpc(56,p,19) && icon.sprite==35 && icon.style==3 && icon.rgba==0xaa0000ff);
    p[13]=6;
    g.interfaceRpc(56,p,18);
    assert(icon.sprite==35);
    g.interfaceRpc(56,p,19);
    assert(icon.sprite==6);
    put(1,NAN); g.interfaceRpc(56,p,19);
    assert(icon.sprite==6);
    assert(g.interfaceRpc(144,p,1) && icon.sprite<0);
    p[0]=100; g.interfaceRpc(56,p,19);
    auto& r=g.peers[0];
    r.id=23; g.peerSlot[23]=1;
    uint8_t b[]={23,0,0,255,0,255,0,0,32,65,32,0,0,0,2,'H','i'};
    assert(g.interfaceRpc(59,b,sizeof b) && !strcmp(r.bubble.text,"Hi") && r.bubble.range==10);
    assert(r.bubble.rgba==0xff00ffff);
    {
        using namespace mp::world_text;
        const mp::Spawn local{10,20,5},owner{10,25,5,90},camera{10,40,5};
        assert(visible(local,owner,5) && !visible(camera,owner,5));
        auto vehicle=transform(owner,2,1,3);
        assert(fabsf(vehicle.x-9)<.001f && fabsf(vehicle.y-27)<.001f && vehicle.z==8);
        mp::Spawn tilted=owner;
        tilted.pitch=1.57079633f;
        assert(fabsf(transform(tilted,0,1,0).z-6)<.001f);
        tilted.pitch=0;
        tilted.roll=1.57079633f;
        assert(fabsf(transform(tilted,1,0,0).z-4)<.001f);
        mp::HitPose bones{};
        bones.set(5,.1f,.2f,.25f);
        const auto sampled=head(owner,bones,true,false,true);
        assert(fabsf(sampled.x-9.8f)<.001f && fabsf(sampled.y-25.1f)<.001f && sampled.z==5.25f);
        assert(head(owner,bones,false,false,true).z<head(owner,bones,false,false,false).z);
        assert(fabsf(bubbleLift(10,1)-.85f)<.001f && fabsf(bubbleLift(10,2)-.995f)<.001f);
        uint8_t packet[15+145]{};
        memcpy(packet,b,15);
        memset(packet+15,'x',145);
        auto send=[&](int length) {
            packet[14]=length;
            assert(g.interfaceRpc(59,packet,15+length));
        };
        send(144);
        assert(strlen(r.bubble.text)==147 && r.bubble.text[36]=='\n');
        packet[15+26]=' ';
        send(40);
        assert(r.bubble.text[26]=='\n' && strlen(r.bubble.text)==40);
        memcpy(packet+15+31,"{AA00BB}",8);
        packet[15+26]='x';
        send(44);
        assert(strstr(r.bubble.text,"\n{AA00BB}"));
        send(145);
        assert(!*r.bubble.text);
        assert(g.interfaceRpc(59,b,sizeof b));
    }
    b[14]=4; g.interfaceRpc(59,b,sizeof b);
    assert(!strcmp(r.bubble.text,"Hi"));
    uint8_t line[]={6,0,0,0,32,0,0,0,2,0,0,0,'G','O'};
    assert(g.interfaceRpc(73,line,sizeof line) && !strcmp(g.banners[6].text,"GO"));
    line[0]=1; line[4]=50; g.interfaceRpc(73,line,sizeof line);
    line[8]=255; g.interfaceRpc(73,line,sizeof line);
    g.update(15);
    assert(!*g.banners[6].text && !strcmp(g.banners[1].text,"GO") && *r.bubble.text);
    g.update(16);
    assert(!*g.banners[6].text && !*r.bubble.text && *g.banners[1].text);
    g.update(34);
    assert(!*g.banners[1].text);
    uint8_t maxText[12+201]={1,0,0,0,50,0,0,0,200};
    memset(maxText+12,'A',201);
    g.interfaceRpc(73,maxText,sizeof maxText-1);
    assert(strlen(g.banners[1].text)==200);
    maxText[8]=201; maxText[12]='B';
    g.interfaceRpc(73,maxText,sizeof maxText);
    assert(g.banners[1].text[0]=='A');
    uint8_t sound[16]={33,4};
    g.interfaceRpc(16,sound,15);
    assert(!g.soundCount);
    for(int i=0;i<18;i++) g.interfaceRpc(16,sound,16);
    assert(g.soundCount==16 && g.sounds[0].event==1057);
    g.leave();
    assert(!g.soundCount && !*g.banners[1].text);
    puts("Map icons, bubbles, GameText and sound queue OK");
}
static void previewChecks() {
    mp::Session g(mp::udp());
    uint8_t p[80]={7};
    auto put=[&](unsigned i,float f) { memcpy(p+i,&f,4); };
    p[33]=5; p[34]=1; p[29]=42; p[43]=155; p[44]=1;
    put(15,100); put(19,75); put(45,-15); put(49,10); put(53,35); put(57,1.2f);
    p[61]=3; p[63]=p[64]=255;
    auto& l=g.labels[0];
    assert(g.interfaceRpc(134,p,67) && l.model==411 && l.selectable && l.image());
    assert(l.primary==3 && l.secondary==-1 && l.background==42 && l.zoom==1.2f);
    assert(l.rotation[0]==-15 && l.rotation[1]==10 && l.rotation[2]==35);
    p[43]=0; put(57,0);
    assert(g.interfaceRpc(134,p,67) && l.model==411);
    p[33]=4; p[65]=12; memcpy(p+67,"LD_BEAT:chit",12);
    assert(g.interfaceRpc(134,p,78) && l.style==5);
    assert(g.interfaceRpc(134,p,79) && l.style==4 && !strcmp(l.text,"LD_BEAT:chit"));
    assert(l.right==100 && l.bottom==75);
    uint8_t update[]={7,0,3,0,'a',':','b'};
    assert(g.interfaceRpc(105,update,sizeof update) && !strcmp(l.text,"a:b"));
    assert(g.interfaceRpc(135,p,2) && l.id<0 && !l.image());
    for (int i=0;i<Session::MaxLabels;i++) {
        p[0]=i; p[1]=i>>8;
        assert(g.interfaceRpc(134,p,79) && g.labels[i].id==i);
    }
    g.selecting=true;
    g.focus=Session::MaxLabels-1;
    g.navigate(1);
    assert(g.focus==0);
    g.navigate(-1);
    assert(g.focus==Session::MaxLabels-1);
    assert(g.interfaceRpc(135,p,2) && g.focus==0);
    g.leave();
    assert(g.labels.size()==96 && g.labels[0].id<0);
    puts("Global and per-player TextDraw limits, focus wrap and reset OK");
}

static void textLabelChecks() {
#ifdef MP_STRINGS
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    const auto initial=mem::tagBytes(mem::TAG_HUD);
    // Encode with the same negotiated Huffman alphabet as the wire decoder.
    unsigned parent[510]{},edge[510]{};
    for (unsigned i=0;i<255;i++) for (unsigned b=0;b<2;b++) {
        parent[mpTree[i][b]]=256+i;
        edge[mpTree[i][b]]=b;
    }
    uint8_t packet[4096]{};
    auto encode=[&](const char* s) {
        memset(packet,0,sizeof packet);
        memset(packet+2,255,4);
        float range=55;
        memcpy(packet+18,&range,4);
        packet[22]=1;
        memset(packet+23,255,4);
        unsigned bit=27*8;
        auto put=[&](unsigned value,unsigned width) {
            assert(bit+width<=sizeof(packet)*8);
            while (width--) {
                if ((value>>width)&1) packet[bit/8]|=128>>(bit%8);
                ++bit;
            }
        };
        unsigned count=0;
        for (auto p=s;*p;p++)
            for (unsigned node=uint8_t(*p);node!=510;node=parent[node]) ++count;
        if (count<16) { put(3,2); put(count,4); }
        else if (count<256) { put(2,2); put(count,8); }
        else { put(0,1); put(count,8); put(count>>8,8); }
        for (;*s;s++) {
            unsigned path=0,n=0;
            for (unsigned node=uint8_t(*s);node!=510;node=parent[node]) {
                assert(n<32);
                path|=edge[node]<<n++;
            }
            put(path,n);
        }
        return (bit+7)/8;
    };
    auto send=[&](unsigned id,unsigned bytes) {
        packet[0]=uint8_t(id);
        packet[1]=uint8_t(id>>8);
        assert(g.interfaceRpc(bytes ? 36 : 58,packet,bytes ? bytes : 2));
    };
    auto& pool=g.text3d;
    auto bytes=encode("Home");
    send(2048,bytes); send(65535,bytes);
    assert(!pool.size());
    for (unsigned i=0;i<1024;i++) { send(1024+i,bytes); send(i,bytes); }
    const unsigned cost=mem::tagBytes(mem::TAG_HUD)-initial;
    assert(pool.size()==2048 && cost<128*1024);
    bytes=encode("{FF8800}Price\n$25000");
    packet[23]=5; packet[24]=0;
    send(1024,bytes);
    const auto* personal=pool.find(1024);
    assert(personal && personal->los && personal->player==5 && personal->range==55);
    assert(!strcmp(personal->text,"{FF8800}Price\n$25000"));
    assert(!strcmp(pool.find(0)->text,"Home"));
    send(1024,bytes-1);
    assert(!strcmp(pool.find(1024)->text,"{FF8800}Price\n$25000"));
    char longText[1026];
    memset(longText,'a',1024); longText[1024]=0;
    send(2047,encode(longText));
    assert(strlen(pool.find(2047)->text)==1024);
    longText[1024]='b'; longText[1025]=0;
    send(2047,encode(longText));
    assert(strlen(pool.find(2047)->text)==1024);
    for (unsigned i=0;i<2048;i+=2) { send(i,0); send(i,0); }
    assert(pool.size()==1024);
    bytes=encode("Car");
    packet[25]=9; packet[26]=0;
    for (unsigned i=0;i<2048;i++) {
        const auto* l=pool.find(i);
        if (i%2) assert(l && l->id==int(i));
        else { assert(!l); send(i,bytes); assert(pool.find(i)->vehicle==9); }
    }
    assert(pool.size()==2048);
    for (unsigned i=0;i<pool.size();i++) assert(pool.find(pool[i].id)==&pool[i]);
#ifdef MP_LEGACY
    shortRpc(g)(40,nullptr,0);
    assert(!pool.size() && mem::tagBytes(mem::TAG_HUD)==initial);
    send(2047,bytes);
    assert(pool.size()==1);
#endif
    g.leave();
    assert(!pool.size() && mem::tagBytes(mem::TAG_HUD)==initial);
    printf("2048 global and personal 3D labels, replacements, recycling and reset OK (%u heap bytes for Home)\n",cost);
#endif
}

static void wreckChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    uint8_t spawn[28]={42,0,0x90,1};
    send(164,spawn,sizeof spawn);
    auto* v=g.vehicle(42);
    assert(v && !v->hp);
    unsigned before=io.sends;
    g.reportVehicleDeath(42);
    assert(io.sends==before && !v->deathReported);
    g.update(1);
    assert(v->wrecked);
    uint8_t hp[6]={42};
    const float full=1000;
    memcpy(hp+2,&full,4);
    send(147,hp,sizeof hp);
    assert(v->hp==1000 && !v->wrecked);
    v->healthDirty=false; // Repair arrives across two ticks.
    uint8_t damage[12]={42};
    send(106,damage,sizeof damage);
    assert(v->repairPending);
    damage[2]=2; damage[6]=4; damage[10]=1; damage[11]=8;
    send(106,damage,sizeof damage);
    assert(!v->repairPending && v->damageDirty);
    g.riding=42;
    before=io.sends;
    g.reportDamage({});
    assert(v->damage.panels==2 && v->damage.doors==4 && v->damage.lights==1 && v->damage.tyres==8);
    v->damageDirty=false;
    g.reportDamage(v->damage);
    assert(io.sends==before);
    auto hit=v->damage;
    hit.tyres|=4;
    g.reportDamage(hit);
    g.reportDamage(hit);
    assert(io.sends==before+1 && v->damage.tyres==12);
    g.clearSeat();
    send(165,spawn,2);
    send(164,spawn,sizeof spawn);
    g.reportVehicleDeath(42);
    assert(io.sends==before+1); // Same ID, new vehicle.
    g.update(2);
    g.update(8002);
    send(106,damage,sizeof damage);
    g.update(15002);
    assert(g.vehicle(42) && g.live());
    g.update(15003);
    assert(!g.vehicle(42) && g.live());
    g.leave();
    puts("Vehicle damage baseline, driver ownership, split repair, ID reuse and wreck expiry OK");
#endif
}
static void pickupPoolChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    auto send=shortRpc(g);
    auto create=[&](int id,float x,int type=2) {
        uint8_t payload[24]{};
        memcpy(payload,&id,4);
        payload[4]=0xbc; payload[5]=4;
        payload[8]=type;
        memcpy(payload+12,&x,4);
        send(95,payload,24);
    };
    auto erase=[&](int id) { send(63,&id,4); };
    // One second of visual simulation must agree across frame rates.
    scm::Checkpoint ring{1,7,0,0,5,2,0,5,5,UINT32_MAX-200};
    auto slow=ring;
    for (unsigned t=10;t<=1000;t+=10) ring.animate(ring.created+t,{4,0,0});
    for (unsigned t=100;t<=1000;t+=100) slow.animate(slow.created+t,{4,0,0});
    assert(ring.heightOffset==slow.heightOffset && ring.heightOffset>0);
    const float previous=ring.heightOffset;
    ring.animate(ring.created+1040,{0,0,5});
    assert(ring.descending && fabsf(ring.heightOffset-previous+.1f)<.0001f);
    for (unsigned t=1080;t<=3000;t+=40) ring.animate(ring.created+t,{0,0,5});
    assert(ring.heightOffset==-.75f && ring.z==5 && ring.forward().z==0);
    ring.animate(ring.created+3320,{4,0,5});
    assert(!ring.descending && !ring.recovering && ring.heightOffset==0);
    uint8_t gate[29]={4};
    float coords[]={1,2,3,1,2,8,4};
    memcpy(gate+1,coords,sizeof coords);
    assert(g.interfaceRpc(38,gate,29));
    auto& race=g.checkpoints[1];
    assert(race.id==1 && race.forward().z==1 && race.radius==4);
    gate[0]=9;
    assert(g.interfaceRpc(38,gate,29));
    assert(race.type==4);
    gate[0]=0;
    send(38,gate,28);
    assert(race.type==4);
    send(107,coords,16);
    assert(g.checkpoints[0].radius==1);
    send(37,nullptr,0);
    assert(g.checkpoints[0].id<0 && race.id==1);
    send(39,nullptr,0);
    assert(race.id<0);
    scm::Checkpoint m{1,0,5,5,5,2,5,5,5};
    assert(m.forward().y==1);
    m.nextZ=7;
    m.move(6,6,6);
    assert(m.forward().z==1 && m.nextZ==8);
    uint8_t icon[19]={99};
    for (int i=0;i<4;i++) {
        icon[13]=i;
        icon[18]=i;
        send(56,icon,19);
        assert(g.icons[99].style==unsigned(i) && g.icons[99].sprite==i);
    }
    icon[18]=4;
    send(56,icon,19);
    assert(g.icons[99].style==3);
    send(144,icon,1);
    assert(g.icons[99].sprite==-1);
    assert(g.pickups.size()==128 && g.scene.zones.size()==64);
    for (int i=0;i<4096;i++) create(i,float(4095-i)*.125f);
    assert(g.pickups.size()==4096 && g.pickups[4095].id==4095);
    const Session::Pickup* nearby[Session::VisiblePickups];
    assert(g.nearbyPickups(0,0,0,nearby)==128);
    bool ids[128]{};
    for (auto* item:nearby) {
        assert(item->id>=3968 && item->id<=4095 && !ids[item->id-3968]);
        ids[item->id-3968]=true;
    }
    assert(!g.nearbyPickups(0,0,100,nearby));
    erase(5);
    create(4095,100);
    assert(g.pickups[5].id<0 && g.pickups[4095].x==100);
    create(5,0);
    assert(g.pickups[5].id==5);
    uint8_t zone[22]{};
    const float bounds[]={20,30,10,40};
    memcpy(zone+2,bounds,sizeof bounds);
    for (int i=0;i<1024;i++) {
        zone[0]=uint8_t(i); zone[1]=uint8_t(i>>8);
        send(108,zone,22);
    }
    assert(g.scene.zones.size()==1024);
    const auto& last=g.scene.zones[1023];
    assert(last.id==1023 && last.x1==10);
    zone[2]=123;
    send(121,zone,6);
    assert(last.flashing && (last.flash&255)==123);
    send(85,zone,2);
    assert(!last.flashing);
    send(120,zone,2);
    assert(last.id<0);
    zone[18]=42;
    send(108,zone,22);
    assert(last.id==1023 && last.colour==42);
    g.leave();
    assert(g.pickups.size()==128 && g.scene.zones.size()==64);
    g.join({},0);
    g.phase=Phase::Playing;
    create(4095,0,14);
    create(1,0,1);
    unsigned before=io.sends;
    g.collect(-5,0,0,true);
    g.update(100);
    g.collect(5,0,0,true);
    assert(io.sends==before+1 && !g.pickups[0].inside);
    g.update(200);
    g.collect(0,0,0,true);
    g.collect(0,0,0,true);
    assert(io.sends==before+2 && g.pickups[0].inside);
    const uint8_t earlyAck[]={0xe2,0,0,1,0};
    g.datagram(earlyAck,sizeof earlyAck);
    g.collect(-5,0,0,false);
    g.update(300);
    g.collect(5,0,0,false);
    g.collect(-5,0,0,true);
    g.update(400);
    ++g.world.interior;
    g.collect(5,0,0,true);
    g.update(700);
    g.collect(-5,0,0,true);
    g.update(710);
    g.collect(5,0,0,true);
    assert(io.sends==before+2); // No sweep on foot, area change, stall or teleport.
    erase(4095);
    create(2,0,14);
    g.update(810);
    g.collect(-5,0,0,true);
    assert(io.sends==before+2); // Newly streamed midway through the segment.
    for (int i=0;i<17;i++) g.clickMap(i,0,0);
    g.update(910);
    g.collect(5,0,0,true);
    assert(g.pickups[0].pending && io.sends==before+19);
    const uint8_t ack[]={0xe2,2,0,18,0};
    g.datagram(ack,sizeof ack);
    g.collect(5,0,0,true);
    assert(!g.pickups[0].pending && io.sends==before+20);
    g.leave();
    g.join({},0);
    g.phase=Phase::Playing;
    create(1,0);
    before=io.sends;
    g.collect(0,0,0,false);
    g.collect(3,0,0,false);
    g.collect(0,0,0,false);
    assert(io.sends==before+1);
    for (int i=0;i<15;i++) g.collect(3,0,0,false);
    g.collect(0,0,0,false);
    assert(io.sends==before+2);
    create(1,0);
    g.collect(0,0,0,false);
    assert(io.sends==before+3);
    erase(1);
    assert(g.pickups[0].id<0);
    create(3,0,1);
    before=io.sends;
    g.collect(0,0,0,true);
    assert(io.sends==before);
    g.update(1000);
    before=io.sends;
    g.collect(0,0,0,false);
    assert(io.sends==before+1 && g.nearbyPickups(0,0,0,nearby)==1);
    g.update(3999);
    before=io.sends;
    g.collect(0,0,0,false);
    assert(io.sends==before);
    g.update(4000);
    before=io.sends;
    g.collect(0,0,0,false);
    assert(io.sends==before+1);
    create(3,0,14);
    g.collect(0,0,0,false);
    assert(io.sends==before+1);
    g.leave();
    // Congestion must not turn an old contact into a reward after a
    // teleport, a spectator transition or a new life.
    for (int event:{12,13,124,14}) {
        g.join({},0);
        g.phase=Phase::Playing;
        create(7,0);
        for (int i=0;i<17;i++) g.clickMap(i,0,0);
        g.collect(0,0,0,false);
        assert(g.pickups[0].pending && g.pickups[0].inside);
        float target[3]={3,0,0};
        unsigned toggle=1;
        float zero=0;
        if (event==124) send(124,&toggle,4);
        else if (event==14) send(14,&zero,4);
        else send(event,target,sizeof target);
        assert(g.pickups[0].id==7 && !g.pickups[0].pending && !g.pickups[0].inside);
        assert(g.pickups[0].fresh && !g.contact.valid);
        g.leave();
    }
    puts("Race gates, icons, 4096 pickups, cooldown, 1024 zones, fast crossings and pending collection OK");
#endif
}
static void sceneChecks() {
    Session::ClassView::Track track{{1,3,5},{5,7,9},UINT32_MAX-99,200};
    Spawn eye{};
    track.sample(eye,UINT32_MAX-49);
    assert(fabsf(eye.x-1.5857864f)<.0001f);
    track.sample(eye,0);
    assert(eye.x==3 && eye.y==5 && eye.z==7);
    track.sample(eye,100);
    assert(!track.duration && eye.x==5 && eye.y==7 && eye.z==9);
    // Roll the platform and turn it 90 degrees. The transmitted centre
    // height contributes to horizontal displacement when tilted.
    scm::ObjectPose support{};
    support.pos[0]=10; support.pos[1]=-5; support.pos[2]=20;
    support.rotate(0,30,90);
    float anchor[3],x,y,height;
    mp_game::supportOffset(support,8,-4,20+sqrtf(3.f),anchor);
    assert(fabsf(anchor[0])<.001f && fabsf(anchor[1]-2)<.001f && fabsf(anchor[2]-2)<.001f);
    support.rotate(0,0,180);
    mp_game::supportPoint(support,anchor,x,y,height);
    assert(fabsf(x-10)<.001f && fabsf(y+7)<.001f && fabsf(height-22)<.001f);
    mp::Scene scene{};
    uint8_t zone[22]={5,0};
    float bounds[]={10,20,30,40};
    memcpy(zone+2,bounds,sizeof bounds);
    zone[18]=10;
    zone[21]=128;
    assert(scene.rpc(108,zone,22,0));
    const auto& z=scene.zones[0];
    assert(z.id==5 && z.y2==40 && z.colour==0x8000000a);
    zone[2]=42;
    assert(scene.rpc(121,zone,6,0) && z.flashing && (z.flash&255)==42);
    assert(scene.rpc(85,zone,2,0) && !z.flashing);
    assert(scene.rpc(120,zone,2,0) && z.id<0);
    uint8_t removal[20]={255,255,255,255};
    memcpy(removal+4,bounds,sizeof bounds);
    assert(scene.rpc(43,removal,20,0));
    assert(scene.removed(1224,10,20,30) && !scene.removed(1224,51,20,30));
    scene.dirty=false;
    assert(scene.rpc(43,removal,20,0) && !scene.dirty && scene.count==1);
    assert(scene.removed(1,10,20,70) && !scene.removed(1,10,20,71));
    float radius=42;
    memcpy(removal+16,&radius,4);
    assert(scene.rpc(43,removal,20,0) && scene.dirty && scene.count==1);
    assert(scene.removed(1,10,20,72));
    scene.reset();
    for (int model=1;model<=8192;model++) {
        memcpy(removal,&model,4);
        assert(scene.rpc(43,removal,20,0));
    }
    assert(scene.count==8192 && scene.removed(8192,10,20,30) && !scene.removed(8448,10,20,30));
    radius=45;
    memcpy(removal+16,&radius,4);
    assert(scene.rpc(43,removal,20,0) && scene.removed(8192,10,20,75));
    scene.reset();
    assert(scene.removals.size()==64 && !scene.removed(1224,10,20,30));
    uint8_t object[40]={1,0,200,4};
    memset(object+35,255,4);
    assert(scene.rpc(44,object,39,0) && scene.objects[0].id<0);
    assert(scene.rpc(44,object,40,0) && scene.objects[0].model==1224);
    // RPC 99 follows the shortest quaternion arc. Corrections do not cancel motion,
    // even across a clock wrap. RPC 122 samples the exact arrival time.
    const auto& moving=scene.objects[0];
    auto yawIs=[&](float degrees) {
        return fabsf(remainderf(moving.rot[2]-degrees,360))<.001f;
    };
    uint8_t move[42]={1},fix[14]={1};
    float path[]={0,0,0,8,0,0,2,0,0,270};
    memcpy(move+2,path,sizeof path);
    const uint32_t start=UINT32_MAX-500;
    assert(scene.rpc(99,move,sizeof move,start));
    scene.advance(start+1000);
    assert(moving.pos[0]==2 && moving.rot[0]==0 && yawIs(-22.5f));
    float correction[]={4,0,0};
    memcpy(fix+2,correction,sizeof correction);
    assert(scene.rpc(45,fix,sizeof fix,start+1000));
    correction[0]=0;
    correction[2]=135;
    memcpy(fix+2,correction,sizeof correction);
    assert(scene.rpc(46,fix,sizeof fix,start+1000));
    scene.advance(start+2000);
    assert(moving.pos[0]==6 && yawIs(202.5f));
    assert(scene.rpc(122,move,2,start+2500));
    scene.advance(start+4000);
    assert(!moving.duration && moving.pos[0]==7 && yawIs(236.25f));
    // A second move reaches the queue before its predecessor. Preserve
    // the starting orientation instead of wrapping elapsed time to 49 days.
    path[9]=360;
    memcpy(move+2,path,sizeof path);
    assert(scene.rpc(99,move,sizeof move,4700));
    scene.advance(9000);
    assert(yawIs(360));
    path[9]=-1000;
    memcpy(move+2,path,sizeof path);
    assert(scene.rpc(99,move,sizeof move,4600));
    assert(moving.start==4700 && yawIs(236.25f));
    scene.advance(9000);
    correction[0]=2; correction[2]=0;
    memcpy(fix+2,correction,sizeof correction);
    assert(scene.rpc(45,fix,sizeof fix,4900));
    scene.advance(5900);
    assert(moving.pos[0]==4 && yawIs(236.25f));
    path[0]=path[3]=7;
    path[9]=360;
    memcpy(move+2,path,sizeof path);
    assert(scene.rpc(99,move,sizeof move,6000));
    assert(!moving.duration && moving.pos[0]==7 && yawIs(360));
    // Equivalent orientations do not spin or divide by zero.
    path[0]=0;
    path[3]=8;
    assert(scene.rpc(44,object,40,0));
    memcpy(move+2,path,sizeof path);
    assert(scene.rpc(99,move,sizeof move,0));
    scene.advance(2000);
    assert(moving.pos[0]==4 && yawIs(0));
    // An omitted axis disables rotation, even with two valid targets.
    for (int axis=0;axis<3;axis++) {
        assert(scene.rpc(44,object,40,0));
        path[7]=path[8]=path[9]=90;
        path[7+axis]=axis==0 ? -999 : -1000;
        memcpy(move+2,path,sizeof path);
        assert(scene.rpc(99,move,sizeof move,0));
        scene.advance(4000);
        assert(moving.pos[0]==8 && !moving.rot[0] && !moving.rot[1] && !moving.rot[2]);
    }
    // Z-X-Y target (90,90,0) cycles the basis. Halfway is a 60 degree
    // rotation around (1,1,1), distinct from interpolating Euler angles.
    path[9]=0;
    memcpy(move+2,path,sizeof path);
    assert(scene.rpc(99,move,sizeof move,0));
    scene.advance(2000);
    scm::ObjectPose halfway{};
    halfway.rotate(moving.rot[0],moving.rot[1],moving.rot[2]);
    for (int i=0;i<3;i++) for (int j=0;j<3;j++)
        assert(fabsf(halfway.basis[i][j]-(i==(j+1)%3 ? -1.f : 2.f)/3)<.001f);
    scene.advance(4000);
    halfway.rotate(moving.rot[0],moving.rot[1],moving.rot[2]);
    for (int i=0;i<3;i++) assert(fabsf(halfway.basis[i][(i+1)%3]-1)<.001f);
    assert(scene.rpc(44,object,40,5000));
    uint8_t attached[80]={};
    memcpy(attached,object,40);
    attached[37]=2; attached[38]=0; attached[63]=1; attached[64]=1;
    uint8_t paint[]={1,0,1,3,255,255,0,0,11,22,33,255};
    memcpy(attached+65,paint+2,sizeof paint-2);
    for (int size=40;size<75;size++) {
        assert(scene.rpc(44,attached,size,0));
        assert(!scene.objects[0].target && scene.materialCount==0);
    }
    assert(scene.rpc(44,attached,75,0));
    assert(scene.objects[0].parent==2 && scene.objects[0].target==mp::Scene::Object::Parent);
    assert(scene.materials[0].index==3 && scene.materials[0].value.color==0xff21160bu);
    paint[8]=99;
    assert(scene.rpc(84,paint,sizeof paint,0) && scene.materials[0].value.color==0xff211663u);
    assert(scene.rpc(47,object,2,0) && scene.objects[0].id<0);
    assert(scene.materialCount==0);
}
static int streamServerTest(const char* port) {
    Session g(udp());
    Config cfg;
    cfg.dl=true;
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    strcpy(cfg.nick,"StreamTest");
    g.join(cfg,0);
    int action=0,destination=-1;
    bool menu=false;
    auto request=[&]() { assert(g.chat("/tests")); menu=true; };
    for (unsigned t=0;t<35000 && g.live();t+=10) {
        usleep(10000);
        g.update(t);
        if (g.phase==Phase::Selecting) g.accept();
        if (g.phase!=Phase::Playing) continue;
        auto& scene=g.scene;
        if (menu && g.dialog.id==41) {
            assert(g.dialog.rows==3);
            g.navigate(action++);
            g.respond(true,"");
            menu=false;
        }
        if (menu) continue;
        if (!action) request();
        else if (action==1 && scene.ordinary==1000 && scene.materialCount==2000) {
            for (auto& o:scene.objects) if (o.material[1] &&
                !strcmp(scene.materials[o.material[1]-1].value.text,"Destination")) destination=o.id;
            if (destination<0) for (unsigned i=0;i<scene.waiting.count;i++) {
                auto& o=scene.waiting.entries[scene.waiting.order[i]];
                if (o.material[1] && !strcmp(scene.materials[o.material[1]-1].value.text,"Destination"))
                    destination=o.id;
            }
            if (destination<0) continue;
            assert(scene.waiting.find(destination));
            g.prioritize(g.spawn);
            int slot=scene.findSlot(destination);
            assert(slot>=0 && scene.objects[slot].material[0]);
            int global=0,personal=0;
            auto verify=[&](const Scene::Object& o) {
                assert(o.material[0] && o.material[1]);
                auto& m=scene.materials[o.material[0]-1];
                assert(m.owner==o.id && m.value.kind==1);
                auto& text=scene.materials[o.material[1]-1];
                assert(text.owner==o.id && text.value.kind==2);
                if (!strcmp(text.value.text,"Street")) ++global;
                else if (!strcmp(text.value.text,"Private")) ++personal;
            };
            for (const auto& o:scene.objects) verify(o);
            for (unsigned i=0;i<scene.waiting.count;i++) verify(scene.waiting.entries[scene.waiting.order[i]]);
            assert(global==500 && personal==499 && !scene.materialFailures);
            printf("1000 objects, 2000 materials, %u queued, destination %d promoted\n",scene.waiting.count,destination);
            request();
        } else if (action==2 && g.world.interior==3 && g.spawn.z==1014 && scene.materialCount==1999) {
            g.prioritize(g.spawn);
            int slot=scene.findSlot(destination);
            if (slot<0) continue;
            auto& o=scene.objects[slot];
            if (!o.material[15]) continue;
            assert(!o.material[0] && !o.material[1] && o.pos[2]==1013);
            assert(!strcmp(scene.materials[o.material[15]-1].value.text,"Inside"));
            request();
        } else if (action==3 && !g.world.interior && !scene.ordinary && g.spawn.z==13.25f) {
            assert(!scene.waiting.count && !scene.materialCount && !scene.materialFailures);
            g.leave();
            puts("World change, interior, reused ID, slot 15 and cleanup OK");
            return 0;
        }
    }
    fprintf(stderr,"Streaming failed at action %d, phase %d, %u objects, %u materials, %s\n",
            action,int(g.phase),g.scene.ordinary,g.scene.materialCount,g.error);
    g.leave();
    return 1;
}
static int visibilityPeer(const char* port) {
    mp::Session g(mp::udp());
    mp::Config cfg;
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    strcpy(cfg.nick,"MarkerPeer");
    g.join(cfg,0);
    bool seen=false;
    unsigned resume=0;
    for (unsigned t=0;t<30000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            if (!resume && g.lines && !strcmp(g.history[(g.lines-1)%mp::Session::History].text,"Pause sync")) {
                resume=t+4100;
                g.chat("/teamtest");
            }
            if (t>=resume) g.onFoot(2495,-1659,12.5f,0,0);
            if (*g.nickname(0)) seen=true;
            else if (seen) break;
        }
        usleep(10000);
    }
    g.leave();
    return seen ? 0 : 1;
}
static void weaponUpdateChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=3;
    io.capture=true;
    auto packet=[&](std::initializer_list<unsigned> expected) {
        assert(io.n==int(expected.size())+5);
        int key=5;
        for (unsigned value:expected) {
            int mask=((key-1)&1) ? (7777^0xcc) : 0;
            assert(io.reply[key++]==uint8_t(encodeByte[value]^mask));
        }
        io.n=0;
    };
    auto rpc=shortRpc(g);
    const uint8_t pistol[]={22,0,0,0,44,1,0,0},knife[]={4,0,0,0,1,0,0,0};
    rpc(22,pistol,8);
    g.update(1);
    packet({204,255,255,255,255,2,22,44,1});
    uint8_t ammo[]={22,43,1};
    rpc(145,ammo,3);
    g.update(100);
    assert(!io.n);
    g.update(101);
    packet({204,255,255,255,255,2,22,43,1});
    g.weaponTarget(999);
    packet({204,231,3,255,255});
    g.weaponTarget(999);
    assert(!io.n);
    g.weaponTarget(65535,0);
    packet({204,255,255,0,0});
    rpc(22,knife,8);
    g.update(102);
    assert(g.gear.selected==4);
    packet({204,255,255,0,0,1,4,1,0});
    rpc(67,pistol,4);
    g.update(103);
    assert(g.gear.selected==22 && !io.n);
    g.weaponTarget();
    packet({204,255,255,255,255});
    rpc(21,nullptr,0);
    g.update(104);
    packet({204,255,255,255,255,1,0,0,0,2,0,0,0});
    g.update(303);
    assert(!io.n);
    g.update(304);
    packet({204,255,255,255,255,1,0,0,0,2,0,0,0});
    g.money=1234;
    g.update(1000);
    assert(!io.n);
    g.update(1001);
    packet({205,210,4,0,0,0,0,0,0});
    g.update(2000);
    packet({6,208,7,0,0}); // Independent two-second ping, no full inventory.
    g.update(2002);
    packet({205,210,4,0,0,0,0,0,0});
    // Replacing a target before the repeat must never resurrect it.
    g.weaponTarget(42);
    packet({204,42,0,255,255});
    g.update(2102);
    g.weaponTarget();
    packet({204,255,255,255,255});
    g.update(2302);
    packet({204,255,255,255,255});
    g.update(2502);
    assert(!io.n);
    g.leave();
    puts("Independent player and actor targets, weapon slot deltas and periodic stats OK");
#endif
}
static void sendRateChecks() {
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=5;
    auto rpc=shortRpc(g);
    uint8_t peer[28]{};
    for (unsigned i:{0u,1u,999u}) {
        peer[0]=uint8_t(i); peer[1]=uint8_t(i>>8);
        rpc(32,peer,sizeof peer);
    }
    assert(g.sendInterval(false)==53 && g.sendInterval(true)==53);
    rpc(163,peer,2);
    assert(g.sendInterval(false)==52);
    g.settings.lan=true;
    assert(g.sendInterval(false)==15 && g.sendInterval(true)==15);
    g.settings.lan=false;
    auto foot=[&](unsigned t,KeySample keys,bool expected) {
        g.update(t);
        g.sampleKeys(keys);
        auto sent=io.sends;
        g.onFoot(1,2,3,0,0);
        assert(io.sends==sent+unsigned(expected));
    };
    foot(1,{0,-80,8},true);
    foot(2,{0,-81,8},true);
    foot(3,{0,-81,8},false);
    foot(4,{},true);
    foot(56,{},false);
    foot(504,{},false);
    foot(556,{},true);
    g.riding=g.cars[0].id=9;
    g.carSlot[9]=1;
    g.cars[0].hp=1000;
    const float stopped[3]{};
    auto drive=[&](unsigned t,KeySample keys,bool expected) {
        g.update(t);
        g.sampleKeys(keys);
        auto sent=io.sends;
        g.drive({},stopped,1000,0,0);
        assert(io.sends==sent+unsigned(expected));
    };
    drive(557,{100,0,8},true);
    drive(558,{100,0,8},false);
    drive(559,{-100,0,32},true);
    drive(611,{-100,0,32},false);
    g.seat=1;
    drive(612,{0,0,1},false);
    drive(663,{0,0,1},true);
    drive(715,{0,0,1},false);
    g.riding=g.seat=0;
    auto aim=[&](unsigned t,bool active,bool expected) {
        g.update(t);
        auto sent=io.sends;
        g.aim(active,false,stopped,float(t)*.001f,0,2,false);
        assert(io.sends==sent+unsigned(expected));
    };
    aim(716,true,true);
    aim(815,true,false);
    aim(816,true,true);
    g.settings.lagComp=2;
    aim(866,true,false);
    aim(916,true,true);
    g.settings.lagComp=0;
    aim(965,true,false);
    aim(966,true,true);
    aim(1965,false,false);
    aim(1966,false,true);
    g.riding=9;
    g.seat=1;
    aim(2966,false,false);
    g.seat=0;
    aim(2967,false,true);
    // Identical aim must refresh independently of movement.
    aim(2968,true,true);
    auto sent=io.sends;
    g.update(3068);
    g.aim(true,false,stopped,2968*.001f,0,2,false);
    assert(io.sends==sent);
    g.update(3469);
    g.aim(true,false,stopped,2968*.001f,0,2,false);
    assert(io.sends==sent+1);
    g.aim(true,false,stopped,0,0,0,true);
    g.aim(true,false,stopped,0,0,17,false);
    assert(io.sends==sent+3);
    g.cars[0].model=560;
    g.cars[0].hp=1000;
    g.cars[0].id=9;
    g.carSlot[9]=1;
    g.settings.lan=true;
    for (unsigned place:{1u,2u,3u,0u}) {
        assert(g.switchSeat() && g.seat==place);
        const unsigned start=3469+((place+3)%4)*60;
        for (unsigned elapsed:{0u,14u,15u,30u,45u,60u}) {
            g.update(start+elapsed);
            const auto before=io.sends;
            g.drive({},stopped,1000,0,0);
            assert(io.sends==before+unsigned(elapsed==0 || elapsed==15 || elapsed==30));
        }
    }
    g.leave();
    puts("Streamed slots, immediate control changes, passenger pacing, heartbeat and aim rates OK");
#endif
}

static void releaseChecks() {
    Fake io;
    io.game=io.footOnly=true;
    Session g(io);
    g.join({},0);
    g.phase=Phase::Playing;
    const float eye[]={0,0,1};
    for (int weapon:{35,36,39,40}) {
        g.gear.selected=weapon;
        for (unsigned tick=0;tick<=5;tick++) {
            g.update((weapon-34)*300+tick*50);
            g.aim(false,!tick,eye,0,0,1,false);
            io.capture=true;
            g.onFoot(0,0,0,0,0);
            io.capture=false;
            assert(io.n>69);
            const int key=io.n-69+5;
            const int mask=((key-1)&1) ? (7777^0xcc) : 0;
            assert(io.reply[key]==uint8_t(encodeByte[tick<5 ? 4 : 0]^mask));
            io.n=0; // Discard this snapshot. Later releases must still reach the wire.
        }
    }
    // A shot queued while driving must not appear on the new seat.
    auto& car=g.cars[0];
    car.id=g.riding=9; car.model=560; car.hp=1000; g.carSlot[9]=1;
    g.gear.give(28,90);
    g.update(3000);
    const float stopped[3]{};
    g.drive({},stopped,1000,0,0); // Publish the changed loadout first.
    g.aim(true,true,eye,0,0,30,false);
    assert(g.switchSeat() && g.seat==1);
    io.footOnly=false;
    auto checkPassenger=[&](int flags,int weapon,int keys,int input) {
        io.capture=true;
        g.drive({},stopped,1000,0,input);
        io.capture=false;
        assert(io.n>25);
        auto check=[&](int index,int value) {
            int key=io.n-25+index;
            int mask=((key-1)&1) ? (7777^0xcc) : 0;
            assert(io.reply[key]==uint8_t(encodeByte[value]^mask));
        };
        check(0,211); check(3,flags); check(4,weapon); check(11,keys);
        io.n=0;
    };
    checkPassenger(1,0,0,0);
    g.update(3050);
    g.aim(true,false,eye,0,0,30,false);
    checkPassenger(65,28,0,4);
    g.update(3100);
    g.aim(true,false,eye,0,0,30,false);
    g.sampleKeys({0,0,1,2});
    g.sampleKeys({});
    checkPassenger(65,28|(2<<6),1,4);
    g.update(3200);
    g.aim(true,true,eye,0,0,29,false);
    checkPassenger(65,28,4,0);
    g.resetKeys();
    g.update(3300);
    g.action.special=24;
    g.attack();
    checkPassenger(129,0,0,4);
    // Keep the next damage report and the local physics state in sync
    // even if packet 209 is rate limited. A driver supersedes both.
    g.action={};
    const float slide[]={2,3,-1},spin[]={.25f,0,-.4f};
    car.sentMotion=3300;
    const unsigned sent=io.sends;
    g.motion(9,{3,4,5,90},slide,spin,810,false,false);
    assert(io.sends==sent && car.pos.x==3 && car.hp==810 && car.updated==3300);
    assert(car.velocity[0]==2 && car.velocity[2]==-1 && car.angular[2]==-.4f);
    g.motion(9,{4,5,6,90},stopped,stopped,810,false,true);
    assert(io.sends==sent+1 && !car.velocity[0] && !car.angular[2]);
    g.seat=0;
    g.motion(9,{8,9,10,0},slide,spin,600,false,true);
    assert(io.sends==sent+1 && car.pos.x==4 && car.hp==810);
    g.leave();
}
static void syncFrameChecks() {
#ifdef MP_LEGACY
    Fake socket;
    socket.game=true;
    Session g(socket);
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=0;
    auto& peer=g.peers[0];
    peer.id=1; g.peerSlot[1]=1;
    auto& cab=g.cars[0]; cab.id=9; cab.model=560; g.carSlot[9]=1;
    auto& trailer=g.cars[1]; trailer.id=10; trailer.model=435; g.carSlot[10]=2;
    // A single unreliable RakNet message. Keep the transport sequence
    // independent from the contents to inject repeats and out-of-order frames.
    uint8_t packet[96]{};
    unsigned bit=0;
    auto bits=[&](unsigned n,unsigned v) {
        while (n--) {
            packet[bit/8]|=((v>>n)&1)<<(7-bit%8);
            ++bit;
        }
    };
    auto le=[&](unsigned n,unsigned v) {
        while (n--) { bits(8,v); v>>=8; }
    };
    auto put=[&](float f) { unsigned w; memcpy(&w,&f,4); le(4,w); };
    auto begin=[&](unsigned serial,unsigned id,unsigned length,int sequence=-1,unsigned who=1) {
        memset(packet,0,sizeof packet); bit=0;
        bits(1,0); le(2,serial); bits(4,sequence<0 ? 6 : 7);
        if (sequence>=0) { bits(5,1); le(2,sequence); }
        bits(1,0);
        if (length<32) { bits(2,2); bits(8,length*8); }
        else { bits(1,0); le(2,length*8); }
        bit=(bit+7)&~7u;
        le(1,id); le(2,who);
    };
    auto send=[&] { g.datagram(packet,(bit+7)/8); };
    auto aim=[&](unsigned serial,float y,float z,float origin) {
        begin(serial,203,34); le(1,53);
        put(0); put(y); put(z); put(origin); put(2); put(3); put(z);
        le(1,193); le(1,42); send();
    };
    aim(65535,1,0,1); aim(0,0,1,4);
    aim(65534,1,0,8); aim(1,0,0,9); aim(1,1,0,NAN);
    assert(peer.hasAim && peer.aimSerial==0 && peer.aimOrigin[0]==4);
    assert(fabsf(peer.pitch+1.5707963f)<.0001f && peer.weaponState==3);
    assert(peer.cameraMode==53 && peer.zoom==1 && peer.aspect==42 && peer.aimZ==1);
    auto passenger=[&](unsigned serial,unsigned seat,int sequence=-1) {
        begin(serial,211,27,sequence); le(2,9); le(1,64|seat); le(1,28);
        le(1,85); le(1,21); le(4,0); le(2,4);
        put(2); put(3); put(4); send();
    };
    passenger(1,1); passenger(2,129);
    assert(peer.seat==1 && peer.cuffed && !peer.aiming && !peer.attacking);
    passenger(3,2); passenger(2,1); passenger(4,4);
    assert(peer.car==9 && peer.seat==2 && peer.health==85 && peer.armour==21);
    assert(!peer.cuffed && peer.attacking && peer.aiming && peer.serial==3);
    begin(4,209,70); le(2,9); le(1,2);
    put(1); put(0); put(0); put(0); put(1); put(0);
    put(1); put(2); put(3); put(.1f); put(0); put(0);
    put(0); put(0); put(.02f); put(875); send();
    assert(cab.loose && cab.hp==875 && cab.predicted(100).angle>5);
    auto driver=[&](unsigned serial,unsigned keys,unsigned weapon=0) {
        // Optional thrust/train data precedes the trailer presence bit.
        begin(serial,200,44); le(2,9); le(2,128); le(2,0); le(2,keys);
        bits(4,0); le(4,0); le(2,0); put(1); put(2); put(3); put(0);
        le(2,850); le(1,240); le(1,weapon); bits(3,3); le(4,12345); bits(1,1); le(2,10); send();
    };
    driver(5,128);
    assert(cab.remoteHandbrake && cab.remoteBrake);
    assert(!peer.seat && !cab.loose && cab.trailer==10 && cab.hp==850);
    assert(cab.landingGear && cab.thrustOrTrainSpeed==12345 && cab.steering==128);
    begin(6,210,57); le(2,10);
    put(1); put(-3); put(3); put(1); put(0); put(0); put(0);
    put(0); put(.1f); put(0); put(.02f); put(0); put(0); send();
    driver(7,32);
    assert(!cab.remoteHandbrake && cab.remoteBrake);
    assert(trailer.loose && fabsf(trailer.predicted(100).pitch-.1f)<.001f);
    assert(fabsf(trailer.predicted(100).y+2.5f)<.001f);
    // Mode 2 impact in world axes on a seated local passenger. RPC 115
    // needs the lateral position in the turned vehicle's own frame.
    g.riding=9; g.seat=1; g.settings.lagComp=2;
    g.targetFrame=[](unsigned number,bool car,Spawn& out) {
        if (car || number) return false;
        out={1,2,3,90};
        return true;
    };
    static bool classified=false;
    g.posePart=[](int id,const float* local)->unsigned {
        classified=id==0 && fabsf(local[0]-.25f)<.001f && fabsf(local[1])<.001f;
        return 6;
    };
    begin(7,206,43); le(1,1); le(2,0);
    put(1); put(2); put(3); put(1); put(2.25f); put(3);
    put(0); put(.25f); put(0); le(1,22); send();
    assert(classified && g.lastPart==6 && g.hitAge()==0);
    g.riding=g.seat=0;
    g.settings.lan=true;
    begin(8,207,35); bits(2,0); le(2,0);
    put(1); put(2); put(3); bits(4,0); le(4,0); le(2,0);
    le(1,240); le(2,0); put(0); bits(2,1); le(2,1189); le(2,260); send();
    assert(cab.driverId==65535 && cab.serial==8 && !cab.remoteBrake);
    assert(!peer.car && peer.blendMs==15 && peer.animation==1189 && peer.animationFlags==260);
    // Invalid entity offsets and self hits must not start a shot or
    // consume the shooter's aim/reload state.
    const auto priorState=peer.weaponState;
    for (int i=0;i<3;i++) {
        begin(9,206,43); le(1,i==0 ? 1 : i==1 ? 3 : 5); le(2,1);
        put(1); put(2); put(3); put(4); put(2); put(3);
        put(i==1 ? -301.f : 0.f); put(0); put(0); le(1,22); send();
        assert(peer.lastBullet==7 && peer.weaponState==priorState);
    }
    // The reported hit was at x=4. The target has since moved to x=1.
    auto shoot=[&](unsigned serial,float offset,int sequence=-1) {
        begin(serial,206,43,sequence); le(1,1); le(2,0);
        put(1); put(2); put(3); put(4); put(2.25f); put(3);
        put(offset); put(.25f); put(0); le(1,22); send();
    };
    g.shotBlocked=[](const float* from,const float* to) {
        assert(from[0]==1 && to[0]==4);
        return true;
    };
    static unsigned pastCalls=0;
    g.pastPart=[](const float* hit,const float* rel,unsigned mode,uint32_t now,mp::ImpactTime& time)->unsigned {
        time={now-200,true};
        assert(mode==2 && hit[0]==4 && rel[0]==0 && rel[1]==.25f);
        ++pastCalls;
        return 7;
    };
    const int hp=g.health;
    shoot(10,0);
    assert(peer.lastBullet==10 && g.health==hp);
    aim(9,1,0,8);
    assert(peer.aimSerial==0 && !peer.weaponState);
    g.shotBlocked=nullptr;
    shoot(10,0);
    assert(g.health==hp);
    aim(13,0,1,6);
    shoot(12,0);
    assert(peer.lastBullet==12 && peer.weaponState==3 && peer.aimOrigin[0]==6);
    assert(!peer.visibleShot(peer.shotTime)); // A newer reload already took over.
    assert(g.health<hp);
    const int after=g.health;
    shoot(14,NAN);
    assert(g.health==after && peer.lastBullet==12);
    g.settings.lagComp=0;
    shoot(15,0);
    assert(g.health==after && peer.lastBullet==12);
    assert(g.lastPart==7 && pastCalls==1);
    g.settings.lagComp=2;
    g.riding=17; g.seat=1;
    g.dynamicCover=[](const float* start,const float* end,unsigned source,unsigned target,uint32_t now,mp::ImpactTime time) {
        assert(time.valid && now-time.stamp==200);
        assert(start[0]==1 && end[0]==4 && !source && target==17);
        return true;
    };
    shoot(14,0);
    g.dynamicCover=nullptr;
    shoot(14,0);
    assert(g.health==after && pastCalls==2);
    // A later aim snapshot overtakes a bullet on the same sync channel.
    begin(16,203,34,30); le(1,53);
    put(0); put(1); put(0); put(1); put(2); put(3); put(0);
    le(1,193); le(1,42); send();
    assert(peer.aimSerial==16);
    shoot(15,0,2);
    assert(g.health==after);
    shoot(15,0,29);
    shoot(15,0,29);
    assert(peer.aimSerial==16);
    assert(g.health<after && pastCalls==3 && g.lastPart==7);
    g.settings.lagComp=0;
    g.riding=g.seat=0;
    g.pastPart=nullptr;
    auto swing=[&](unsigned serial,int animation,int weapon) {
        begin(serial,207,35); bits(2,0); le(2,4);
        put(1); put(2); put(3); bits(4,0); le(4,0); le(2,0);
        le(1,240); le(1,weapon); le(1,0); put(0); bits(2,1); le(2,animation); le(2,260); send();
    };
    swing(16,1136,0);
    assert(peer.contact);
    peer.contact=false;
    peer.strikeTime-=350;
    swing(18,1137,0); // lost the neutral packet
    assert(peer.contactAnimation==1137);
    assert(peer.contact);
    peer.contact=false;
    swing(17,1136,0);
    swing(19,1137,0);
    assert(!peer.contact);
    swing(20,747,4);
    assert(peer.contact && peer.knifeContact);
    peer.contact=false;
    peer.strikeTime-=700;
    swing(21,747,4);
    assert(!peer.contact);
    g.settings.lan=false;
    g.settings.footMs=50;
    g.update(200);
    swing(22,747,4);
    assert(peer.blendMs==100 && !peer.contact);
    g.update(250);
    swing(23,747,4);
    assert(peer.blendMs==50 && !peer.contact);
    g.settings.lagComp=2;
    swing(26,0,30);
    shoot(25,0);
    assert(peer.weapon==30 && peer.shotWeapon==22 && !peer.visibleShot(250));
    shoot(28,0);
    swing(27,0,30);
    assert(peer.weapon==22 && peer.visibleShot(250));
    assert(!peer.visibleShot(peer.shotTime+450));
    assert(peer.visibleShot(peer.shotTime+1099,1100));
    assert(!peer.visibleShot(peer.shotTime+1100,1100));
    swing(29,0,30);
    assert(!peer.visibleShot(250));
    peer.syncWeapon(22,30,260);
    assert(!peer.visibleShot(260)); // Switching back cannot replay recoil.
    assert(peer.shotSeen && peer.lastBullet==28);
    const uint8_t door[]={1,0,9,0,1};
    shortRpc(g)(26,door,5,30);
    assert(peer.door.vehicle==9 && !peer.door.exiting);
    passenger(31,1);
    assert(peer.car==9 && !peer.door.vehicle);
    shortRpc(g)(154,door,4,33);
    passenger(32,1);
    assert(!peer.car && peer.door.exiting);
    passenger(35,1);
    shortRpc(g)(154,door,4,34);
    assert(peer.car==9 && !peer.door.vehicle);
    shortRpc(g)(154,door,4,36);
    shortRpc(g)(26,door,5,37);
    shortRpc(g)(154,door,4,36); // A delayed exit cannot cancel a new approach.
    assert(peer.door.reserves(9,1,250));
    shortRpc(g)(154,door,4,39);
    shortRpc(g)(26,door,5,37); // Nor can a late approach reopen that door.
    passenger(38,1);
    assert(!peer.car && !peer.door.vehicle);
    g.update(850);
    driver(40,256,28);
    assert(peer.aiming && !peer.attacking && peer.aimHeading>1.57f);
    driver(41,64|4,28);
    assert(peer.aiming && peer.attacking && peer.aimHeading<-1.57f);
    aim(42,1,0,1);
    driver(43,256,28);
    assert(peer.aiming && fabsf(peer.aimHeading)<.001f);
    // Seat switches have no approach RPC. Resolve crossing 211s, but
    // never let an older passenger snapshot override a forced RPC 70.
    g.id=2;
    g.riding=9; g.seat=1;
    assert(g.switchSeat() && g.seat==2);
    passenger(44,2);
    assert(g.seat==1 && peer.seat==2);
    assert(cab.driverId==65535 && !cab.steering && cab.serial==44);
    const uint8_t forced[]={9,0,3};
    shortRpc(g)(70,forced,3,45);
    passenger(46,3);
    assert(g.seat==3 && peer.seat!=3);
    // Lost passenger updates during a drive-by. Only a newer driver
    // packet can confirm a muzzle now far from the previous seat.
    g.riding=g.seat=0;
    g.settings.lagComp=1;
    auto& displaced=g.peers[1];
    displaced.id=3; g.peerSlot[3]=2;
    displaced.car=9; displaced.seat=1; displaced.health=100;
    displaced.synced=displaced.cuffed=displaced.attacking=true;
    displaced.serial=48;
    passenger(47,1);
    assert(peer.seat==2 && displaced.car==9);
    displaced.serial=46;
    passenger(47,1);
    assert(peer.seat==1 && !displaced.car && !displaced.cuffed && !displaced.attacking);
    g.update(1200);
    auto driveBy=[&](unsigned seq,float x) {
        begin(seq,206,43); le(1,0); le(2,65535);
        put(x); put(2); put(3); put(30); put(2); put(3);
        put(0); put(0); put(0); le(1,28); send();
    };
    driveBy(48,18);
    assert(peer.lastBullet==28);
    g.peers[1].id=3; g.peerSlot[3]=2;
    begin(49,200,44,-1,3); le(2,9); le(4,0); le(2,0);
    bits(4,0); le(4,0); le(2,0); put(18); put(2); put(3); put(.8f);
    le(2,65535); le(2,32768); le(2,32768);
    le(2,850); le(1,240); le(1,0); bits(4,0); send();
    assert(cab.driverId==3);
    driveBy(50,24);
    assert(peer.lastBullet==28);
    driveBy(51,18);
    assert(peer.lastBullet==51);
    g.update(1360);
    driveBy(52,18);
    assert(peer.lastBullet==51);
    // A new driver takes the seat even if the previous exit was lost.
    driver(55,0);
    assert(cab.driverId==1 && !g.peers[1].car && !trailer.loose);
    // Old driver tries a delayed passenger switch. Its exit was lost.
    begin(53,211,27,-1,3); le(2,9); le(1,2); le(1,0);
    le(1,100); le(1,0); le(4,0); le(2,0);
    put(2); put(3); put(4); send();
    assert(!g.peers[1].car);
    // The new driver had already towed this trailer before the takeover.
    begin(52,210,57); le(2,10);
    put(88); put(13); put(19); put(1); put(0); put(0); put(0);
    for (int i=0;i<6;++i) put(0);
    send();
    assert(!trailer.loose && trailer.pos.x!=88);
    begin(54,200,38,-1,3); le(2,9); le(4,0); le(2,0);
    bits(4,0); le(4,0); le(2,0); put(25); put(2); put(3); put(0);
    le(2,850); le(1,240); le(1,0); bits(4,0); send();
    assert(cab.driverId==1 && cab.pos.x==1 && !g.peers[1].car);
    passenger(56,1);
    auto loose=[&](unsigned seq,unsigned who,float x) {
        begin(seq,209,70,-1,who); le(2,9); le(1,0);
        put(1); put(0); put(0); put(0); put(1); put(0);
        put(x); put(2); put(3);
        for (int j=0;j<6;j++) put(0);
        put(780); send();
    };
    loose(59,3,30); loose(58,1,50);
    assert(cab.loose && cab.source==3 && cab.pos.x==30);
    driver(57,0);
    assert(cab.loose && peer.seat==1);
    driver(60,0);
    assert(!cab.loose && !peer.seat && cab.driverId==1);
    // Server transform RPCs do not detach the trailer or release either seat.
    g.riding=9; g.seat=1;
    auto rpc=shortRpc(g);
    uint8_t transform[14]={9,0};
    const float xyz[]={17,18,19};
    memcpy(transform+2,xyz,sizeof xyz);
    cab.pos.pitch=.25f; cab.pos.roll=-.1f;
    rpc(159,transform,13,61);
    assert(cab.pos.x==1);
    rpc(159,transform,14,64);
    assert(cab.pos.x==17 && cab.pos.y==18 && cab.pos.z==19);
    assert(cab.driverId==1 && cab.trailer==10 && peer.car==9 && !peer.seat);
    assert(cab.pos.pitch==.25f && cab.pos.roll==-.1f && cab.correction);
    driver(63,0);
    assert(cab.pos.x==17);
    cab.correction=false;
    cab.velocity[0]=7;
    const float angle=120;
    memcpy(transform+2,&angle,4);
    rpc(160,transform,6,66);
    assert(cab.headingDirty && !cab.correction && cab.pos.angle==120 && cab.velocity[0]==7);
    assert(cab.driverId==1 && cab.pos.x==17 && cab.trailer==10);
    assert(g.riding==9 && g.seat==1);
    begin(67,210,57); le(2,10);
    put(17); put(13); put(19); put(1); put(0); put(0); put(0);
    for (int i=0;i<6;++i) put(0);
    send();
    assert(trailer.loose && trailer.pos.x==17 && trailer.serial==67);
    driver(68,0);
    assert(cab.pos.x==1 && cab.serial==68);
    g.riding=g.seat=0;
    passenger(70,1);
    loose(69,3,80);
    assert(!cab.loose && cab.pos.x==1 && cab.driverId==65535);
    loose(71,3,45);
    assert(cab.loose);
    memcpy(transform+2,xyz,sizeof xyz);
    rpc(159,transform,14,73);
    loose(72,3,50);
    assert(!cab.loose && cab.pos.x==17);
    loose(74,3,55);
    assert(cab.loose && cab.pos.x==55);
    cab.stampMotion(65535,900);
    assert(!cab.staleMotion(0,901) && cab.staleMotion(65534,901) && !cab.staleMotion(65534,2900));
    g.leave();

    // With lag compensation off, use the current pose and a fresh aim
    // sample once. The same fire control must never duplicate packet 206.
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=0; g.health=100; g.armour=0;
    g.pastPart=nullptr; g.dynamicCover=nullptr; g.shotBlocked=nullptr;
    peer={}; peer.id=1; g.peerSlot[1]=1;
    peer.synced=peer.attacking=peer.hasAim=true;
    peer.weapon=22; peer.aimSerial=1;
    HitPose head{};
    head.set(5,0,0,.75f);
    peer.aimOrigin[2]=.75f;
    auto replay=[&] { g.replayShot(peer,{0,8,0},head,35,300); };
    for (int mode:{1,2}) {
        g.settings.lagComp=mode;
        replay();
        assert(!peer.shotSeen);
    }
    g.settings.lagComp=0;
    peer.weaponState=3; replay();
    assert(!peer.shotSeen);
    peer.weaponState=2; replay(); replay();
    assert(peer.shotSeen && g.lastPart==9 && g.health==92);
    peer.aimSerial++; replay();
    assert(g.health==92);
    g.update(350); replay();
    assert(g.health==92 && peer.lastBullet==1);
    peer.time=peer.aimTime=350;
    g.shotBlocked=[](const float*,const float*) { return true; };
    replay();
    assert(peer.lastBullet==2 && g.health==92);
    g.shotBlocked=nullptr;

    // A nearer car shields the local player. Only its driver applies damage.
    auto& coverCar=g.cars[0];
    coverCar={};
    coverCar.id=17;
    g.carSlot[17]=1;
    static Vehicle* replayCar;
    replayCar=&coverCar;
    g.traceVehicle=[](const float*,const float*,unsigned source,unsigned,float& depth,float* local) -> Vehicle* {
        if (source==17 || depth<=4) return nullptr;
        depth=4;
        local[0]=.8f;
        return replayCar;
    };
    auto nextShot=[&] {
        const auto tick=peer.time+350;
        g.update(tick);
        peer.time=peer.aimTime=tick;
        ++peer.aimSerial;
        replay();
    };
    nextShot();
    assert(g.health==92 && coverCar.hp==1000);
    g.riding=17; g.seat=1;
    nextShot();
    assert(coverCar.hp==1000 && g.health==92);
    g.seat=0;
    g.shotBlocked=[](const float*,const float* end) { assert(end[1]==4); return true; };
    nextShot();
    assert(coverCar.hp==1000);
    g.shotBlocked=nullptr;
    g.team=peer.team=5;
    g.vehicleFriendlyFire=false;
    nextShot();
    assert(coverCar.hp==1000);
    g.vehicleFriendlyFire=true;
    nextShot();
    replay();
    assert(coverCar.hp==992 && coverCar.hitBy==1 && coverCar.hitWeapon==22);
    g.tyreHit=[](Vehicle& v,const float* local,bool own) {
        assert(!own && local[0]==.8f);
        v.damage.tyres|=1;
        return true;
    };
    nextShot();
    assert(coverCar.hp==992 && coverCar.damage.tyres==1 && g.health==92);
    g.tyreHit=nullptr;
    g.traceVehicle=nullptr;
    replayCar=nullptr;
    g.leave();

    // Burst straddles the 16-bit serial wrap. The middle shot arrives
    // after the last one, twice, and must not restart the kick.
    for (unsigned mode:{1u,2u}) {
        g.join({},0);
        g.phase=Phase::Playing;
        g.id=0; g.health=100; g.armour=0;
        g.settings.lagComp=mode;
        peer={}; peer.id=1; g.peerSlot[1]=1;
        peer.health=100; peer.to={1,2,3};
        shoot(65535,0,20);
        shoot(1,0,22);
        // Pistol damage is 8.25 per round with fractional carry.
        assert(g.health==83);
        g.update(50);
        shoot(0,0,21);
        shoot(0,0,21);
        shoot(65535,0,20);
        assert(g.health==75 && peer.lastBullet==1 && peer.shotTime==0);
        assert(peer.visibleShot(99,100) && !peer.visibleShot(100,100));
        g.update(200);
        shoot(65534,0,19);
        assert(g.health==75);
        g.leave();
    }

    // A passenger position can overtake the only fresh firing ray.
    g.join({},0);
    g.phase=Phase::Playing;
    g.settings.lagComp=0;
    g.id=0; peer={}; peer.id=1; g.peerSlot[1]=1;
    g.health=100; g.armour=0;
    cab={}; cab.id=9; cab.model=560; g.carSlot[9]=1;
    passenger(42,1,42);
    assert(peer.seat==1 && peer.attacking && peer.weapon==28);
    begin(41,203,34,41); le(1,53);
    put(0); put(1); put(0); put(2); put(3); put(4); put(0);
    le(1,128); le(1,42); send();
    assert(peer.hasAim && peer.aimSerial==41);
    aim(40,1,0,7);
    assert(peer.aimOrigin[0]==2);
    for (int i=0;i<2;i++) g.replayShot(peer,{2,11,3.25f},head,35,100);
    assert(g.health==92 && g.lastPart==9 && peer.visibleShot(0));
    g.leave();

    // Missing packed animations fall back to controls and planar velocity.
    g.join({},0);
    g.phase=Phase::Playing;
    g.id=0;
    peer={}; peer.id=1; g.peerSlot[1]=1;
    using Gait=Remote::Gait;
    auto sendGait=[&](unsigned seq,unsigned keys,float horizontal,float vz,unsigned anim=0,unsigned special=0) {
        g.update(seq*50);
        const float length=hypotf(horizontal,vz);
        begin(seq,207,31+(length ? 6 : 0)+(anim ? 4 : 0));
        bits(2,0); le(2,keys);
        put(1); put(2); put(3); bits(4,0); le(4,0); le(2,0);
        le(1,240); le(1,0); le(1,special); put(length/50);
        if (length) for (float axis:{horizontal,0.f,vz})
            le(2,unsigned(lroundf(32767.5f*(1+axis/length))));
        bits(1,0); bits(1,anim!=0);
        if (anim) le(4,anim);
        send();
        assert(peer.serial==seq && fabsf(peer.speed-horizontal)<.001f);
    };
    sendGait(1,1024,2.6f,0); assert(peer.gait==Gait::Walk);
    sendGait(2,0,4.5f,0); assert(peer.gait==Gait::Run);
    sendGait(3,8,7.4f,0,0x80040123u);
    assert(peer.gait==Gait::Sprint && !peer.animation && !peer.animationFlags);
    sendGait(4,32,0,6); assert(peer.gait==Gait::Launch);
    sendGait(5,0,0,2); assert(peer.gait==Gait::Glide);
    sendGait(6,0,0,-3); assert(peer.gait==Gait::Glide);
    sendGait(7,0,0,0); assert(peer.gait==Gait::Land);
    sendGait(8,0,0,0); assert(peer.gait==Gait::None);
    sendGait(9,8,4,0,0x01040000u|1231);
    assert(peer.gait==Gait::None && peer.animation==1231 && peer.animationFlags==260);
    const uint8_t remoteId[]={1,0};
    shortRpc(g)(87,remoteId,2,11);
    assert(!peer.animation && !peer.animationFlags && peer.serial==11);
    begin(10,207,35); bits(2,0); le(2,0);
    put(1); put(2); put(3); bits(4,0); le(4,0); le(2,0);
    le(1,240); le(1,0); le(1,11); put(0); bits(2,1); le(4,1231); send();
    assert(!peer.animation && !peer.action.special);
    sendGait(12,0,0,0,0,24);
    sendGait(13,0,0,0,0,3);
    assert(peer.action.special==24);
    sendGait(14,0,0,0,0,25);
    sendGait(15,0,0,0,0,4);
    shortRpc(g)(87,remoteId,2,14);
    assert(peer.action.special==25);
    sendGait(16,0,0,0,0,11);
    sendGait(17,0,0,0,0,13);
    assert(!peer.action.special);
    // Packet 207 with nonzero XYZ and a negative Z sign. A yaw-only
    // decoder uses the wrong axis for this orientation.
    g.update(900);
    begin(18,207,31); bits(2,0); le(2,0);
    put(1); put(2); put(3); bits(4,1);
    le(2,16384); le(2,16384); le(2,32768);
    le(1,240); le(2,0); put(0); bits(2,0); send();
    assert(peer.serial==18 && peer.to.angle>67 && peer.to.angle<69 &&
           peer.to.pitch>.14f && peer.to.pitch<.16f && peer.to.roll>.7f);
    unsigned drink=0,smoke=0;
    for (unsigned i=1;*mp::animationName(i);++i) {
        if (!strcmp(mp::animationName(i),"BAR:DNK_STNDM_LOOP")) drink=i;
        if (!strcmp(mp::animationName(i),"GANGS:SMKCIG_PRTL")) smoke=i;
    }
    assert(drink && smoke);
    sendGait(19,0,0,0,drink,22);
    assert(peer.action.index==drink);
    sendGait(20,0,0,0,drink,21);
    assert(peer.action.special==21 && !*peer.action.name);
    sendGait(21,0,0,0,smoke,21);
    assert(peer.action.index==smoke);
    sendGait(22,0,0,0,smoke,20);
    assert(peer.action.special==20 && !*peer.action.name);
    sendGait(23,0,4,0,1231,20);
    assert(peer.action.holding() && peer.animation==1231 && !*peer.action.name);
    g.leave();
    puts("FootSync gait keys, vertical speed, jump, landing and queued animation flags OK");

    // Decode actual 20 Hz movement packets with one-way delay, jitter,
    // burst loss and order inversions. Sample the display at 100 Hz.
    struct MotionStats {
        double speedError{},positionError{};
        float peak{};
        unsigned count{};
        void record(float before,float current,float speed,float expected) {
            float measured=(current-before)*100;
            float error=measured-speed;
            speedError+=error*error;
            positionError+=fabsf(current-expected);
            peak=fmaxf(peak,fabsf(measured));
            count++;
        }
        void report(const char* name,int loss) const {
            printf("%s %2d%% loss: speed RMSE %.3f m/s, peak %.3f m/s, mean position error %.3f m (%u frames)\n",
                   name,loss,sqrt(speedError/count),peak,positionError/count,count);
        }
    };
    MotionStats foot[2][11]{},carStats[2][11]{};
    unsigned scenarios=0,backsteps=0,oldBacksteps=0;
    for (int spread:{0,1}) for (int ping:{50,100,150,200,250,300}) for (int loss:{0,1,5,10}) {
        if (spread && !loss) continue;
        g.join({},0);
        g.phase=Phase::Playing;
        g.id=0;
        g.settings.footMs=50;
        g.settings.lan=false;
        peer={}; peer.id=1; g.peerSlot[1]=1;
        g.peers[1].id=2; g.peerSlot[2]=2;
        auto& car=g.cars[0];
        car={}; car.id=9; car.model=560; g.carSlot[9]=1;
        int due[100],received=0,last=-1,inversions=0;
        for (int i=0;i<100;i++) {
            const int jitter=i%10==5 ? 85 : (i*37%81)-40;
            due[i]=i*50+ping/2+(jitter<-ping/2 ? -ping/2 : jitter);
            // The permutation drops exactly the requested fraction and
            // leaves both boundary samples intact for the endpoint checks.
            if (spread ? (i*37+17)%100<loss : (i>=40 && i<40+loss)) due[i]=-1;
        }
        VehicleFollow follower;
        float previous=0,rendered=0,old=0,y=0,z=0;
        bool fresh=true;
        for (int now=0;now<=5400;now+=10) {
            g.update(now);
            assert(g.phase==Phase::Playing);
            for (int i=0;i<100;i++) if (due[i]>=0 && due[i]<=now) {
                due[i]=-1;
                ++received;
                begin(2*i+1,207,37); bits(2,0); le(2,0);
                put(i*.25f); put(0); put(0); bits(4,0); le(4,0); le(2,0);
                le(1,240); le(2,0); put(.1f); le(2,65535); le(2,32768); le(2,32768); bits(2,0); send();
                begin(2*i+2,200,44,-1,2); le(2,9); le(4,0); le(2,0);
                bits(4,0); le(4,0); le(2,0); put(i*2.f); put(0); put(0); put(.8f);
                le(2,65535); le(2,32768); le(2,32768);
                le(2,850); le(1,240); le(1,0); bits(4,0); send();
                if (i<last) ++inversions;
                else last=i;
                assert(peer.serial==2*last+1 && car.pos.x==last*2.f);
            }
            if (last<0) continue;
            const float x=peer.sample(now).x;
            assert(x>=previous-.0001f && x<=peer.to.x+.501f);
            // Compare with the sender timeline after nominal one-way latency
            // and the negotiated 50 ms foot blend. Exclude startup and idle tail.
            const int elapsed=now-ping/2;
            const bool measure=elapsed>=300 && elapsed<=4900;
            if (measure) foot[spread][loss].record(previous,x,5,(elapsed-50)*.005f);
            previous=x;
            float motion[3];
            const auto target=car.predicted(now,motion);
            const float before=rendered;
            const float gap=fabsf(target.x-rendered);
            const float oldStep=(target.x-old)*car.renderBlend(fabsf(target.x-old),0,fabsf(motion[0]),.01f,true,fresh);
            old+=oldStep;
            oldBacksteps+=oldStep<-.001f;
            float blend=follower.advance(car,now,target,motion,.01f,true,fresh,rendered,y,z);
            if (measure) carStats[spread][loss].record(before,rendered,40,elapsed*.04f);
            backsteps+=rendered<before-.001f;
            assert(blend>0 && blend<=1);
            if (!fresh && gap<=20) assert(blend<1);

            fresh=false;
        }
        assert(received==100-loss && last==99 && inversions);
        assert(fabsf(previous-25.25f)<.001f && fabsf(rendered-204)<.2f);
        g.leave();
        ++scenarios;
    }
    Vehicle car{};
    assert(car.renderBlend(12,0,40,.016f,true,false)<.25f);
    assert(car.renderBlend(30,0,40,.016f,true,false)==1);
    car.correction=true;
    assert(car.renderBlend(12,0,40,.016f,true,false)==1);
    for (int spread:{0,1}) for (int loss:{0,1,5,10}) {
        if (spread && !loss) continue;
        foot[spread][loss].report(spread ? "Foot scattered" : "Foot burst",loss);
        carStats[spread][loss].report(spread ? "Car scattered" : "Car burst",loss);
        // Guard both smoothness and tracking. Freezing a character can
        // reduce speed variation while leaving it behind the sender.
        auto check=[](const MotionStats& m,double rms,double mean,float peak) {
            assert(m.count && m.speedError<=rms*rms*m.count);
            assert(m.positionError<=mean*m.count && m.peak<=peak);
        };
        check(foot[spread][loss],loss<=1 ? 1.4 : loss==5 ? 2.2 : 3.0,
              loss<=1 ? .08 : loss==5 ? .13 : .28,14);
        check(carStats[spread][loss],loss<=1 ? 5 : loss==5 ? 12 : 20,
              loss<=1 ? .5 : loss==5 ? .7 : 1.75,107);
    }
    printf("Driver backwards steps over 1 mm: %u -> %u\n",oldBacksteps,backsteps);
    assert(!backsteps);
    printf("%u simulated RTT/loss scenarios (50-300 ms, 0/1/5/10%% drops) OK\n",scenarios);
#endif
}
static void vehicleFollowChecks() {
    // Test the native per-axis correction boundaries, including a
    // diagonal whose Euclidean distance exceeds the horizontal limit.
    auto snaps=[](float dx,float dy,float dz,bool loose,bool air) {
        VehicleFollow filter;
        Vehicle v{};
        v.loose=loose;
        v.driverId=loose ? 65535 : 1;
        float x=0,y=0,z=0;
        const float stationary[3]{};
        return filter.advance(v,100,{dx,dy,dz},stationary,.016f,true,false,x,y,z,air)==1;
    };
    assert(!snaps(8,-8,.5f,false,false));
    assert(snaps(-8.01f,0,0,false,false));
    assert(snaps(0,0,-.51f,false,false));
    assert(!snaps(0,0,2,false,true));
    assert(snaps(0,0,2.01f,false,true));
    assert(!snaps(6,6,3,true,false));
    assert(snaps(0,-6.01f,0,true,false));
    assert(snaps(0,0,-3.01f,true,true));
    VehicleFollow follower;
    Vehicle car{};
    const float velocity[]={30,0,2};
    for (int fps:{10,20,30,60,120}) {
        float x=0,y=0,z=0,old=0;
        for (int frame=1;frame<=fps;frame++) {
            const float dt=1.f/fps;
            const Spawn target{30.f*frame/fps,0,2.f*frame/fps};
            old+=(target.x-old)*car.renderBlend(target.x-old,0,30,dt,true,false);
            follower.advance(car,0,target,velocity,dt,true,false,x,y,z);
            assert(fabsf(x-target.x)<.0001f && fabsf(z-target.z)<.0001f);
        }
        printf("Driver lag at 30 m/s, %d Hz: %.3f -> %.3f m\n",fps,30-old,30-x);
    }
    float x=10,y=0,z=0;
    follower.advance(car,0,{7,1,0},velocity,.016f,true,false,x,y,z);
    assert(fabsf(x-10)<.001f && y>0 && y<1);
    const float reverse[]={-30,0,0};
    follower.advance(car,0,{9,1,0},reverse,.016f,true,false,x,y,z);
    assert(x<10);
    car.correction=true;
    follower.advance(car,0,{12,0,1},velocity,.016f,true,false,x,y,z);
    assert(x==12 && y==0 && z==1);
    car.correction=false;
    // A 700 ms blackout at 40 m/s leaves a 22 m gap after the bounded
    // prediction. A normal update must not teleport the car at recovery.
    for (int fps:{20,30,60,120}) for (int scenario=0;scenario<6;++scenario) {
        VehicleFollow filter;
        Vehicle v{};
        const float fast[]={40,0,0};
        const uint32_t start=0xffffff00u;
        v.driverSnapshot(7,{},fast,start);
        float u=0,w=0,h=0;
        const float dt=1.f/fps;
        filter.advance(v,start,v.pos,fast,dt,true,true,u,w,h);
        u=6;
        const uint32_t resume=start+700;
        v.driverSnapshot(scenario==1 ? 8 : 7,{scenario==2 ? 60.f : 28.f,0,0},fast,resume);
        v.correction=scenario==3;
        v.loose=scenario==4;
        filter.advance(v,resume,v.pos,fast,dt,true,scenario==5,u,w,h);
        if (scenario) { assert(u==v.pos.x); continue; }
        assert(u>6 && u<=6+107*dt);
        for (int frame=1;frame<=fps;++frame) {
            const unsigned time=frame*1000/fps;
            const unsigned sent=time/50*50;
            if (resume+sent!=v.updated)
                v.driverSnapshot(7,{28+.04f*sent,0,0},fast,resume+sent);
            const float before=u;
            float motion[3];
            auto target=v.predicted(resume+time,motion);
            filter.advance(v,resume+time,target,motion,dt,true,false,u,w,h);
            assert(u>=before && u-before<=107*dt);
        }
        assert(fabsf(u-68)<.2f);
    }
    puts("Long driver gap recovery, owner changes, corrections and clock wrap OK");
    // A passenger can observe the impact in driver sync or in the
    // first unoccupied sample after the rider was thrown off.
    for (unsigned scenario=0;scenario<6;scenario++) {
        BikePassenger passenger;
        Vehicle bike{};
        bike.id=2; bike.driverId=1; bike.updated=100; bike.velocity[1]=22;
        float change[3]{};
        assert(!passenger.impact(bike,100,change));
        bike.updated=150; bike.velocity[1]=2; bike.hp=930;
        if (scenario==1) {
            bike.driverId=65535;
            assert(!passenger.impact(bike,150,change));
            bike.loose=true; bike.source=1;
        }
        if (scenario==2) bike.correction=true;
        if (scenario==3) bike.driverId=3;
        if (scenario==4) bike.updated=400;
        if (scenario==5) bike.hp=1000;
        assert(passenger.impact(bike,bike.updated,change)==(scenario<2));
        if (scenario<2) assert(change[1]==-20);
        assert(!passenger.impact(bike,bike.updated,change));
    }
    VehicleFollow follow;
    float motion[3]{};
    car.driverSnapshot(42,{},velocity,100);
    auto step=[&](unsigned now,bool push,float vx) {
        car.predicted(now,motion);
        follow.contact(car,now,.02f,push,vx,0,motion);
        return motion[0];
    };
    assert(step(100,false,0)==30);
    const float impact=step(120,true,-50);
    assert(impact>20 && impact<21);
    assert(step(140,false,impact)>impact && motion[0]<30);
    car.driverSnapshot(42,{1.5f,0,0},velocity,150);
    assert(step(160,true,0)==30);
    assert(step(180,true,20)<30);
    car.driverSnapshot(43,{},reverse,180);
    assert(step(200,true,20)==-30);
    assert(step(340,true,20)==0);
}
static void predictionChecks() {
    vehicleFollowChecks();
    mp::Remote r{};
    r.synced=true;
    r.time=100;
    r.from=r.to={0,0,0,179};
    const float east[]={5,0,0},north[]={0,5,0},stop[]={0,0,0};
    // A stale position just behind our display should not make the runner
    // step backwards. The wire target and lateral correction must survive.
    Remote late=r;
    late.footSnapshot({-.15f,.1f,0,0},east,150);
    assert(late.to.x==-.15f && late.sample(175).x==0);
    assert(fabsf(late.sample(175).y-.040625f)<.0001f);
    assert(fabsf(late.sample(250).x-.1f)<.0001f);
    const float west[]={-5,0,0};
    late.footSnapshot({-.1f,.1f,0,0},west,250);
    assert(late.sample(300).x<0);
    r.footSnapshot({.25f,0,0,-179},east,150);
    const auto turned=r.sample(175).angle;
    assert(fabsf(remainderf(turned-179,360.f)-2*(1-powf(.75f,.75f)))<.001f);
    Remote turn=r;
    turn.from.angle=0; turn.to.angle=90;
    assert(fabsf(turn.sample(250).angle-90*(1-.75f*.75f*.75f))<.001f);
    // A pitched and rolled pose must follow a single quaternion arc.
    // Two 50 ms steps yield the same orientation as one 100 ms step.
    Remote tilt{};
    tilt.synced=true;
    // WXYZ = (sqrt(0.5), 0, 0.5, -0.5) rotates 90 degrees around
    // (0,1,-1)/sqrt(2). Its intermediate pitch is nonlinear.
    tilt.to={0,0,0,54.73561f,7,-.52359878f,.95531662f};
    tilt.surf.vehicle=1;
    const auto halfway=tilt.sample(50);
    const float sine=sinf(.78539816f*(1-powf(.75f,1.5f)));
    assert(fabsf(halfway.pitch-asinf(-sine*sine))<.00001f);
    assert(halfway.roll>0 && halfway.angle>0 && halfway.angle<55);
    const auto full=tilt.sample(100);
    tilt.from=halfway;
    tilt.time=50;
    const auto split=tilt.sample(100);
    assert(fabsf(full.angle-split.angle)<.001f && fabsf(full.pitch-split.pitch)<.0001f &&
           fabsf(full.roll-split.roll)<.0001f && split.skin==7);
    tilt.surf={};
    tilt.from=tilt.to={};
    tilt.footSnapshot({1,0,0},stop,100);
    assert(fabsf(tilt.sample(101).x-.005594f)<.00001f && tilt.sample(150).x==1);
    for (auto axis:{Spawn{2,2,1},Spawn{2.01f,0,0},Spawn{0,-2.01f,0},Spawn{0,0,-1.01f}}) {
        Remote correction{};
        correction.synced=true;
        correction.footSnapshot(axis,east,50);
        const bool snap=axis.x>2 || axis.y< -2 || axis.z< -1;
        assert((correction.travel[0]==0)==snap);
        assert(correction.from.x==(snap ? axis.x : 0) && correction.from.y==(snap ? axis.y : 0) &&
               correction.from.z==(snap ? axis.z : 0));
    }
    for (unsigned gap:{50u,73u,100u,150u,350u}) {
        float x=gap<150 ? gap*.005f : .75f;
        assert(fabsf(r.sample(150+gap).x-x)<.0001f);
    }
    r.footSnapshot({.75f,0,0,90},north,250);
    assert(fabsf(r.from.x-.5f)<.001f && fabsf(r.sample(350).y-.25f)<.001f);
    r.footSnapshot({.75f,.25f,0,90},stop,350);
    assert(r.sample(490).y==.25f);
    r.footSnapshot({30,40,5,0},north,500);
    assert(r.sample(500).x==30 && r.sample(700).y==40);
    const float fast[]={100,0,0};
    r.footSnapshot({31,40,5,0},fast,550);
    assert(r.sample(750).x==32);
    r.surf.vehicle=1;
    assert(r.sample(750).x==31);
    r.surf={};
    r.time=0xfffffff0u;
    assert(r.sample(84).x==32);
    // A sideways impact or abrupt braking changes velocity without
    // continuing the pre-impact pitch, roll and yaw.
    for (const float* after:{east,north}) {
        Vehicle hit{};
        const float approach[]={0,25,0};
        hit.driverSnapshot(7,{},approach,100);
        hit.driverSnapshot(7,{0,1,0,5,0,.1f,.05f},after,150);
        assert(!hit.turnRate && !hit.acceleration && !hit.angular[0] && !hit.angular[1] && !hit.angular[2]);
        assert(fabsf(hit.predicted(300).angle-5)<.001f);
    }
    // The same 50 ms turn arriving early or late must keep its yaw rate.
    const float fastEast[]={20,0,0};
    for (unsigned gap:{25u,50u,95u,125u}) {
        mp::Vehicle turn{};
        turn.driverSnapshot(5,{},fastEast,100);
        turn.driverSnapshot(5,{1,0,0,3},fastEast,100+gap);
        assert(fabsf(turn.turnRate-60)<.01f);
        assert(fabsf(turn.predicted(150+gap).angle-6)<.01f);
    }
    Remote runner{};
    runner.synced=true;
    runner.travel[0]=5;
    runner.footSnapshot({3,0,0},east,600);
    assert(runner.from.x<1 && runner.to.x==3);
    runner.footSnapshot({9,0,0},east,1200);
    assert(runner.from.x==9 && !runner.travel[0]);
    mp::Vehicle v{};
    v.driverSnapshot(7,{0,0,0,179},north,100);
    v.driverSnapshot(7,{0,.25f,0,-179},north,150);
    for (unsigned delay:{25u,49u,81u,123u,150u,520u}) {
        const auto p=v.predicted(150+delay);
        const float dt=delay<150 ? delay*.001f : .15f;
        assert(fabsf(p.angle-(-179.f+40*dt))<.001f);
        assert(p.x<0 && fabsf(p.y-(.25f+5*dt))<.002f);
    }
    float motion[3];
    v.predicted(250,motion);
    assert(fabsf(motion[0]+.34878f)<.001f && fabsf(motion[1]-4.98782f)<.001f);
    v.predicted(301,motion);
    assert(!motion[0] && !motion[1] && !motion[2]);
    // At 20 Hz, predict a missing braking packet without reversing past zero.
    mp::Vehicle braking{};
    const float rolling[]={0,1,-2},slow[]={0,.5f,-2};
    braking.driverSnapshot(7,{},rolling,100);
    braking.driverSnapshot(7,{},slow,150);
    auto halted=braking.predicted(300,motion);
    assert(fabsf(halted.y-.0125f)<.0001f && fabsf(halted.z+.3f)<.0001f);
    assert(!motion[1] && motion[2]==-2);
    braking.driverSnapshot(7,{},rolling,200);
    assert(fabsf(braking.predicted(300,motion).y-.15f)<.0001f && fabsf(motion[1]-2)<.001f);
    braking.driverSnapshot(8,{},slow,250);
    assert(!braking.acceleration);
    braking.driverSnapshot(8,{},fast,300);
    assert(!braking.acceleration && fabsf(braking.predicted(450,motion).x-6)<.001f && !motion[0]);
    braking.correction=true;
    assert(!braking.predicted(420,motion).x && !motion[0]);
    v.driverSnapshot(7,{0,1,0,-174},stop,300);
    assert(v.predicted(450).angle==-174 && v.predicted(450).y==1);
    v.driverSnapshot(7,{200,200,0,-170},east,350);
    assert(v.turnRate==0);
    v.driverSnapshot(8,{200,201,0,-166},north,400);
    assert(v.turnRate==0);
    v.driverSnapshot(8,{200,201.1f,0,-165,0,.03f,.015f},north,415);
    auto bank=v.predicted(430);
    assert(bank.pitch>.059f && bank.roll>.029f && bank.angle>-164.1f);
    float rates[]={1,2,3},a,b,c;
    HitFrame::worldRates(bank,rates);
    HitFrame::localRates(bank,rates,a,b,c);
    assert(fabsf(a-1)+fabsf(b-2)+fabsf(c-3)<.0001f);
    float chassis[]={1,2,3};
    HitFrame::worldRates(bank,chassis,false);
    HitFrame::localRates(bank,chassis,a,b,c,false);
    assert(fabsf(a-1)+fabsf(b-2)+fabsf(c-3)<.0001f && chassis[2]==3);
    r.blendMs=15; r.from={}; r.to={.075f,0,0}; r.time=0xfffffff0;
    r.travel[0]=5;
    assert(fabsf(r.sample(0xffffffff).x-.075f)<.0001f && fabsf(r.sample(200).x-.225f)<.0001f);
    puts("Foot and driver prediction, packet gaps, turns, stops, teleports and clock wrap OK");
}
// Run against a private loopback server and issue gmx from its console.
static int restartTest(const char* port,bool reconnect) {
    mp::Config cfg;
    strcpy(cfg.nick,"LocalRestart");
    if (strlen(port)>=sizeof cfg.port) return 2;
    strcpy(cfg.port,port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    bool playing=false;
    const auto revision=g.gameRevision;
    for (unsigned t=0;t<30000 && g.live();t+=10) {
        if (reconnect) g.service(t,"");
        else g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing) {
            if (playing && g.gameRevision!=revision) {
                printf("Respawn after %s OK, unhandled RPCs %u, packets %u\n",
                       reconnect ? "reconnect" : "mode restart",g.unknownRpcs,g.unknownPackets);
                g.leave();
                return 0;
            }
            if (!playing) {
                puts(reconnect ? "First spawn OK, ready for outage" : "First spawn OK, ready for gmx");
                fflush(stdout);
            }
            playing=true;
            g.onFoot(g.spawn.x,g.spawn.y,g.spawn.z-.9f,0,0);
        }
        usleep(10000);
    }
    fprintf(stderr,"Restart failed, phase %d, %s\n",int(g.phase),g.error);
    g.leave();
    return 1;
}
static void redirectChecks() {
    Config cfg;
    cfg.dl=true;
    Downloads d;
    assert(d.openURL(cfg,"http://cdn.example.org/model",0));
    cfg.publicDL=true;
    for (auto addr:{"10.0.0.1","127.0.0.1","169.254.169.254","192.168.1.1","172.16.0.1","224.0.0.1"})
        assert(!Downloads::publicAddress(inet_addr(addr)));
    assert(Downloads::publicAddress(inet_addr("8.8.8.8")));
    for (auto url:{"http://127.0.0.1:80/", "http://192.168.0.1/", "http://user@cdn.example.org/",
                   "http://cdn.example.org:25/", "https://cdn.example.org:80/", "http://cdn.example.org/\rx"})
        assert(d.openURL(cfg,url,0) && d.fd<0);
    assert(!d.openURL(cfg,"http://cdn.example.org/a/b.dff",0) && d.stage==Downloads::Resolve);
    auto response=[&](const char* line) {
        d.used=snprintf(d.header,sizeof d.header,"HTTP/1.1 307 Temporary Redirect\r\n%s\r\n\r\n",line);
        return d.response(cfg,1);
    };
    assert(!response("location: ../new/a?x=1#fragment") && !strcmp(d.resource,"/new/a?x=1"));
    assert(!response("LOCATION: //media.example.org:8080/tex.txd") && !strcmp(d.host,"media.example.org"));
    assert(!response("Location: ?token=abc") && !strcmp(d.resource,"/tex.txd?token=abc"));
    assert(response("Location: /first\r\nLocation: /second"));
    assert(response("Location: http://169.254.169.254/"));
    assert(response("Location: /sixth") && d.redirects==6);
    d.reset();

    assert(!d.openURL(cfg,"http://cdn.example.org/model",0));
    assert(!response("Location: https://download.example.org/models/file"));
    assert(d.secure && d.port==443 && strstr(d.request,"Host: download.example.org\r\n"));
    assert(!response("Location: ./skin") && d.secure && !strcmp(d.resource,"/models/skin"));
    assert(!response("Location: //edge.example.org:8443/a") && d.secure && d.port==8443);
    assert(response("Location: http://edge.example.org/a"));
    assert(response("Location: https://127.0.0.1/"));
    d.reset();
    cfg.publicDL=false;
    assert(d.openURL(cfg,"https://external.example.org/",0));
    cfg.publicDL=true;

    // A shortened IPv4 literal takes the resolver path on Linux. The
    // resulting loopback address must still be blocked before connect.
    assert(!d.openURL(cfg,"http://127.1/test",0) && d.stage==Downloads::Resolve);
    const char* rejected=nullptr;
    for (unsigned i=0;i<2000 && !rejected;i++) {
        unsigned next;
        uint32_t sum;
        rejected=d.tick(cfg,i,next,sum);
        usleep(1000);
    }
    assert(rejected && d.fd<0 && (!strcmp(rejected,"DL NONPUBLIC ADDRESS") ||
                                  !strcmp(rejected,"DL DNS ERROR")));
    d.reset();

    // Exercise the nonblocking HTTP pump including a redirect body and
    // a second TCP connection. The CRC is the standard 123456789 vector.
    int listener=socket(AF_INET,SOCK_STREAM,0);
    sockaddr_in local{};
    local.sin_family=AF_INET;
    local.sin_addr.s_addr=htonl(INADDR_LOOPBACK);
    socklen_t length=sizeof local;
    assert(listener>=0 && !bind(listener,reinterpret_cast<sockaddr*>(&local),length));
    assert(!getsockname(listener,reinterpret_cast<sockaddr*>(&local),&length) && !listen(listener,2));
    snprintf(cfg.port,sizeof cfg.port,"%u",unsigned(ntohs(local.sin_port)));
    char dir[]="/tmp/sanopendreas-http-XXXXXX";
    assert(mkdtemp(dir));
    snprintf(d.path,sizeof d.path,"%s/test.dff",dir);
    d.total=d.received=1;
    d.models[0].type=2;
    d.models[0].size[0]=9;
    d.models[0].crc[0]=0xcbf43926;
    d.total=d.received=3;
    d.models[1]=d.models[2]=d.models[0];
    d.models[1].world=7;
    d.models[2].size[0]++;
    char url[100];
    snprintf(url,sizeof url,"http://127.0.0.1:%s/a/start",cfg.port);
    assert(!d.openURL(cfg,url,1));
    unsigned now=1,action;
    uint32_t checksum;
    auto pump=[&](Downloads::Stage target) {
        for (int i=0;i<1000 && d.stage!=target;i++) {
            if (auto why=d.tick(cfg,++now,action,checksum)) { fprintf(stderr,"%s\n",why); assert(false); }
            usleep(1000);
        }
        assert(d.stage==target);
    };
    for (int i=0;i<2;i++) {
        pump(Downloads::Header);
        int peer=accept(listener,nullptr,nullptr);
        char request[512]{};
        assert(peer>=0 && recv(peer,request,sizeof request-1,0)>0);
        assert(strstr(request,i ? "GET /final HTTP/" : "GET /a/start HTTP/"));
        const char* reply=i ? "HTTP/1.0 200 OK\r\n\r\n123456789" :
            "HTTP/1.1 302 Found\r\nLocation: ../final\r\n\r\nignored";
        assert(send(peer,reply,strlen(reply),0)==ssize_t(strlen(reply)));
        close(peer);
        pump(i ? Downloads::Scan : Downloads::Connect);
    }
    close(listener);
    assert(d.models[1].ready==1 && !d.models[2].ready);
    assert(d.models[0].ready==1 && !remove(d.path) && !rmdir(dir));
    puts("DL public address policy, redirect limits, relative URLs and HTTP checksum OK");
}

static void largeManifestChecks(const mp::Config& cfg) {
    mp::Downloads d;
    constexpr unsigned limit=39001;
    uint8_t record[39]{};
    auto put=[&](unsigned offset,uint32_t value) {
        for (unsigned i=0;i<4;i++) record[offset+i]=uint8_t(value>>(8*i));
    };
    auto add=[&](unsigned slot,unsigned count,int id) {
        put(0,slot);
        put(4,count);
        record[8]=id>0 ? 1 : 2;
        put(9,0xffffffff);
        put(13,id>0 ? 7 : 1337);
        put(17,id);
        put(21,slot);
        put(25,77);
        put(29,9);
        put(33,9);
        return d.receive(179,record,sizeof record,cfg,1);
    };
    assert(add(0,limit+1,-1000) && add(limit,limit,-1000) && !d.total);
    // Exercise incremental registration as well as a sparse announcement.
    for (unsigned i=0;i<513;i++) assert(!add(i,i+1,-1000-int(i)));
    d.models[512].ready=3;
    assert(!add(limit-1,limit,30000));
    assert(d.received==514 && d.index(30000)==int(limit-1));
    assert(d.models[512].ready==3 && d.index(-1512)==512);
    unsigned action=0,checksum=0;
    assert(!d.tick(cfg,101,action,checksum) && !action);
    for (unsigned i=513;i<limit-1;i++)
        assert(!add(i,limit,i<29001 ? -1000-int(i) : 20001+int(i-29001)));
    assert(d.received==limit && d.index(-30000)==29000 && d.index(20001)==29001);
    assert(!add(512,limit,-1512) && d.received==limit && d.models[512].ready==3);
    assert(!add(512,limit,-1000) && d.index(-1512)<0 && d.index(-1000)==0);
    assert(!d.receive(180,nullptr,0,cfg,2) && d.index(-1000)==512);
    assert(!add(0,limit,-1512) && d.index(-1512)==0 && d.received==limit);
    assert(add(0,UINT32_MAX,-1000) && d.index(-1512)==0 && d.total==limit);
    d.reset();
    assert(!d.total && d.index(30000)<0 && !add(0,1,20001) && d.index(20001)==0);
    puts("DL 39001 model slots, growth, sparse delivery, replacement and reset OK");
}

static void downloadChecks() {
    redirectChecks();
    mp::Config cfg;
    assert(!cfg.dl);
    cfg.dl=true;
    largeManifestChecks(cfg);
    mp::Downloads d;
    uint8_t model[39]={0,0,0,0,1,0,0,0,2,1,0,0,0,0x39,5,0,0,0x18,0xfc,0xff,0xff};
    model[29]=model[33]=9;
    assert(d.receive(179,model,38,cfg,0));
    assert(!d.receive(179,model,sizeof model,cfg,0));
    assert(d.base(-1000)==-1);
    {
        // An inactive creation remains addressable across a later RPC 48.
        Scene scene;
        uint8_t object[40]={1};
        memcpy(object+2,model+17,4);
        memset(object+35,255,4);
        assert(scene.rpc(44,object,sizeof object,0,&d));
        assert(scene.objects[0].custom==-1000 && scene.objects[0].model==1337);
        assert(d.index(-1000)<0);
        d.models[0].ready=3;
        auto revision=d.revision;
        assert(!d.receive(179,model,sizeof model,cfg,0));
        assert(d.revision==revision && d.models[0].ready==3);
        model[25]=9;
        assert(!d.receive(179,model,sizeof model,cfg,0));
        assert(d.revision!=revision && d.models[0].ready==1);
        model[25]=0;
        d.reset();
        uint8_t skin[39]={0,0,0,0,1,0,0,0,1,7,0,0,0,7,0,0,0,0x21,0x4e};
        skin[29]=skin[33]=9;
        assert(!d.receive(179,skin,sizeof skin,cfg,0));
        assert(d.base(20001)==7 && !d.world);
        unsigned request=0;
        uint32_t crc=0;
        assert(!d.tick(cfg,100,request,crc) && request==181);
        d.reset();
        assert(!d.receive(179,model,sizeof model,cfg,0));
        d.models[1]=d.models[0];
        d.models[1].world=-1;
        d.models[1].base=1238;
        d.total=d.received=2;
        assert(d.base(-1000)==1238);
        d.world=1;
        assert(d.base(-1000)==1337);
        d.reset();
        assert(!d.receive(179,model,sizeof model,cfg,0));
    }
    uint8_t world[4]={1};
    assert(!d.receive(48,world,4,cfg,1) && d.base(-1000)==1337);
    world[0]=0;
    assert(!d.receive(48,world,4,cfg,2));
    unsigned action=0;
    uint32_t checksum=0;
    assert(!d.tick(cfg,101,action,checksum) && !action);
    assert(!d.tick(cfg,102,action,checksum) && action==184);
    assert(!d.tick(cfg,103,action,checksum) && !action);
    world[0]=1;
    assert(!d.receive(48,world,4,cfg,104) && d.pending);
    assert(!d.receive(185,nullptr,0,cfg,105) && d.stage==mp::Downloads::Scan);
    d.stage=mp::Downloads::Url;
    uint8_t link[64]={6,1};
    const char* url="http://127.0.0.10:7777/test.dff";
    link[6]=strlen(url);
    memcpy(link+7,url,link[6]);
    assert(d.receive(183,link,7+link[6],cfg,120) && d.fd<0);
    assert(d.tick(cfg,20106,action,checksum));
    d.reset();
    assert(d.stage==mp::Downloads::Idle && !d.total && !d.world);
#ifdef MP_LEGACY
    Fake io;
    io.game=true;
    Session g(io);
    auto send=shortRpc(g);
    g.join({},0);
    g.phase=Phase::Playing;
    send(48,world,4);
    assert(!g.downloads.world);
    g.join(cfg,0);
    g.phase=Phase::Playing;
    send(48,world,4);
    assert(g.downloads.world==1);
    const uint8_t skin[]={0,0,7,0,0,0,0x21,0x4e,0,0};
    g.id=0;
    send(153,skin,sizeof skin);
    assert(g.spawn.skin==7);
    g.leave();
#endif
    puts("DL world filtering, URL policy, acknowledgement, reset and skin layout OK");
}
static int downloadTest(const char* port) {
    mp::Config cfg;
    cfg.dl=true;
    if (strlen(port)>=sizeof cfg.port) return 2;
    strcpy(cfg.nick,"LocalDL");
    strcpy(cfg.port,port);
    mp::Session g(mp::udp());
    g.join(cfg,0);
    for (unsigned t=0;t<60000 && g.live();t+=10) {
        g.update(t);
        if (g.phase==mp::Phase::Selecting) g.accept();
        if (g.phase==mp::Phase::Playing && g.downloads.total && g.downloads.stage==mp::Downloads::Idle) {
            printf("DL spawn OK, %u models, %u bytes requested, %u unknown RPCs\n",
                   g.downloads.total,g.downloads.budget,g.unknownRpcs);
            g.leave();
            return 0;
        }
        usleep(10000);
    }
    fprintf(stderr,"DL failed, phase %d, stage %d, %u models, %s\n",int(g.phase),
            int(g.downloads.stage),g.downloads.total,g.error ? g.error : "");
    g.leave();
    return 1;
}
// Local TLS fixture in mp_https.py. Exercise the real RPC 183 path.
static int tlsDownload(const char* port,const char* path) {
    Config cfg;
    cfg.dl=true;
    snprintf(cfg.port,sizeof cfg.port,"%s",port);
    Downloads d;
    d.total=d.received=1;
    d.models[0].type=2;
    d.models[0].size[0]=9;
    d.models[0].crc[0]=0xcbf43926;
    d.stage=Downloads::Url;
    snprintf(d.path,sizeof d.path,"%s",path);
    uint8_t rpc[256]={6,1,0x26,0x39,0xf4,0xcb};
    rpc[6]=snprintf(reinterpret_cast<char*>(rpc+7),sizeof rpc-7,"https://127.0.0.1:%s/start",port);
    const char* why=d.receive(183,rpc,rpc[6]+7,cfg,0);
    for (unsigned t=1;!why && t<5000 && !d.models[0].ready;t++) {
        unsigned action;
        uint32_t checksum;
        why=d.tick(cfg,t,action,checksum);
        usleep(1000);
    }
    if (why) fprintf(stderr,"%s\n",why);
    return !why && d.models[0].ready==1 ? 0 : 1;
}

// Loopback only. Drop one large datagram, hold the next and release
// it behind its successor. Never inspect or change protocol framing.
struct BurstTransport final : mp::Transport {
    bool active{},dropped{},reordered{};
    uint8_t held[1502]{};
    int length{};
    bool open(const char* ip,uint16_t port) override { return mp::udp().open(ip,port); }
    void close() override { mp::udp().close(); }
    bool send(const uint8_t* p,unsigned n) override { return mp::udp().send(p,n); }
    int receive(uint8_t* out,unsigned cap) override {
        if (length && reordered) {
            assert(unsigned(length)<=cap);
            memcpy(out,held,length);
            int n=length;
            length=0;
            return n;
        }
        for (;;) {
            int n=mp::udp().receive(out,cap);
            if (!active || n<256 || reordered) return n;
            if (!dropped) { dropped=true; continue; }
            if (!length) {
                assert(unsigned(n)<=sizeof held);
                memcpy(held,out,n);
                length=n;
                continue;
            }
            reordered=true;
            return n;
        }
    }
};

// One loopback attempt. A browser reply alone cannot establish compatibility.
// The input monitor confirms that the server processed Spawn and a command.
static int compatibilityTest(const char* port,bool dl=false,bool encryption=false) {
    mp::Config cfg;
    cfg.dl=dl;
    cfg.ompEncryption=encryption;
    if (!*port || strlen(port)>=sizeof cfg.port) return 2;
    strcpy(cfg.port,port);
    strcpy(cfg.nick,"[Test]Local.32");
    if (!cfg.valid()) return 2;
    mp::Client query(mp::udp());
    query.connect(cfg,0);
    for (unsigned t=10;t<=5000 && query.active();t+=10) {
        usleep(10000);
        query.update(t);
        if (query.status()!=mp::State::Online) continue;
        query.requestVersion(t);
        if (query.playerStatus()==mp::State::Offline) query.requestPlayers(t);
        if (*query.serverVersion() && query.playerStatus()==mp::State::Online) break;
    }
    printf("Info=%s version=%s players=%u list=%s\n",query.info().name,query.serverVersion(),
           query.info().players,query.playerStatus()==mp::State::Online ? "OK" : "unavailable");
    const auto clients=query.allowedClients();
    const auto art=query.serverArtwork();
    printf("query=%s clients=%s artwork=%s\n",query.status()==mp::State::Online ? "online" : "unavailable",
           clients==mp::AllowedClients::Both ? "both" : clients==mp::AllowedClients::DL ? "dl" :
           clients==mp::AllowedClients::Classic ? "classic" : "unknown",
           art==mp::Artwork::On ? "on" : art==mp::Artwork::Off ? "off" : "unknown");
    query.disconnect();
    const bool burst=getenv("PC_TEST_MP_BURST")!=nullptr;
    BurstTransport transport;
    mp::Session session(transport);
    unsigned revision=0;
    session.join(cfg,0);
    bool selected=false,spawned=false;
    for (unsigned t=10;t<=12000 && session.live();t+=10) {
        usleep(10000);
        session.update(t);
        if (!selected && session.phase==mp::Phase::Selecting && session.downloads.stage==mp::Downloads::Idle) {
            printf("Classes=%u skin=%u\n",session.classes,session.spawn.skin);
            selected=true;
            session.accept();
        }
        if (session.phase!=mp::Phase::Playing) continue;
        session.onFoot(session.spawn.x,session.spawn.y,session.spawn.z-.9f,0,0);
        if (!spawned) {
            revision=session.dialogRevision;
            transport.active=burst;
            if (!session.chat(burst ? "/burst" : "/tests")) break;
            spawned=true;
        }
        if (selected && session.dialog.id==(burst ? 43 : 31)) {
            if (burst) {
                printf("Burst drop=%d reorder=%d deliveries=%u bytes=%zu first=%d\n",transport.dropped,transport.reordered,session.dialogRevision-revision,strlen(session.dialog.body),session.dialog.body[0]);
                if (!transport.dropped || !transport.reordered || session.dialogRevision!=revision+4 ||
                    strlen(session.dialog.body)!=3500 || session.dialog.body[0]!='3') break;
                for (int i=1;i<3500;i++) assert(session.dialog.body[i]=='a'+i%26);
                puts("Four split dialogs recovered after loss and reordering");
            }
            if (session.ompEncrypted()!=encryption) return 1;
            printf("omp_receive=%s\n",session.ompEncrypted() ? "encrypted" : "legacy");
            puts("Spawn and server dialog confirmed");
            session.leave();
            return 0;
        }
    }
    fprintf(stderr,"Compatibility test stopped at %s (%s)\n",
            spawned ? "server dialog" : selected ? "spawn" : "join/class selection",
            *session.error ? session.error : "no confirmation");
    session.leave();
    return 1;
}

int main(int argc, char **argv) {
    // A controller may request lock-on offline. Online, neither input mode
    // can steer the crosshair, even while firing from a vehicle.
    static_assert(combat_rules::assisted(false,false));
    static_assert(!combat_rules::assisted(true,false));
    static_assert(!combat_rules::assisted(true,true));
    if (argc==3 && !strcmp(argv[1],"--compat-omp")) return compatibilityTest(argv[2],false,true);
    if (argc==3 && !strcmp(argv[1],"--compat-dl-omp")) return compatibilityTest(argv[2],true,true);
    if (argc==3 && !strcmp(argv[1],"--compat-dl")) return compatibilityTest(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--compat")) return compatibilityTest(argv[2]);
    if (argc==4 && !strcmp(argv[1],"--https")) return tlsDownload(argv[2],argv[3]);
    if (argc==3 && !strcmp(argv[1],"--dl")) return downloadTest(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--restart")) return restartTest(argv[2],false);
    if (argc==3 && !strcmp(argv[1],"--reconnect")) return restartTest(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--streaming")) return streamServerTest(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--visibility-peer")) return visibilityPeer(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--hud-send")) return hudPeer(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--hud-watch")) return hudPeer(argv[2],false);
#ifdef MP_LEGACY
    if (argc==2 && !strcmp(argv[1],"--crowd")) { crowdChecks(); pressureChecks(); return 0; }
#endif
    downloadChecks();
    reportChecks();
    deferredChecks();
#ifdef MP_LEGACY
    dlRegistrationChecks();
    targetLifetimeChecks();
#endif
    physicsChecks();
    audioStreamChecks();
    serverHudChecks();
    previewChecks();
    textLabelChecks();
    wreckChecks();
    pickupPoolChecks();
    sceneChecks();
    seatChecks();
    if (argc==3 && !strcmp(argv[1],"--parachute")) return flightObserver(argv[2],false);
    if (argc==3 && !strcmp(argv[1],"--heavy")) return flightObserver(argv[2],true);
    if (argc==2 && !strcmp(argv[1],"--avatars")) return avatarObserver(false);
    if (argc==2 && !strcmp(argv[1],"--props")) return avatarObserver(true);
    if (argc==2 && !strcmp(argv[1],"--traffic")) return vehicleObserver();
    if (argc==4 && !strcmp(argv[1],"--traffic-relay")) return vehicleObserver(argv[2],argv[3]);
    if (argc==2 && !strcmp(argv[1],"--interface")) return interfaceTest();
    if (argc==3 && !strcmp(argv[1],"--outbox")) return chatBurst(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--chat")) return chatBurst(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--physics-peer")) return spectated(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--spectated")) return spectated(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--team-target")) return teamTest(argv[2],false);
    if (argc==3 && !strcmp(argv[1],"--team-shooter")) return teamTest(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--car-driver")) return vehicleHitTest(argv[2],true);
    if (argc==3 && !strcmp(argv[1],"--car-shooter")) return vehicleHitTest(argv[2],false);
    if (argc==3 && !strcmp(argv[1],"--object-surf")) return platformObserver(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--surf")) return surfDriver(argv[2]);
    if (argc==3 && !strcmp(argv[1],"--driveby")) return driveByObserver(argv[2]);
    if (argc==2 && !strcmp(argv[1],"--observe")) return observeTest();
    if (argc==2 && !strcmp(argv[1],"--shooter")) return combatTest(true);
    if (argc==2 && !strcmp(argv[1],"--target")) return combatTest(false);
    if (argc==3 && !strcmp(argv[1],"--peer")) return peerTest(argv[2]);
    weaponUpdateChecks();
    sendRateChecks();
    releaseChecks();
    syncFrameChecks();
    predictionChecks();
    checks();
    sessionChecks();
    spaceChecks();
    outboundChecks();
    recoveryChecks();
    spawnFlowChecks();
    dialogChecks();
    legacyMenuChecks();
    receiveWindowChecks();
    orderingChecks();
    chatChecks();
    combatChecks();
    spawnChecks();
    puts("Query validation, timeout, refresh and disconnect OK");
    if (argc == 1)
        return 0;
    mp::Client client(mp::udp());
    client.connect({}, 0);
    for (unsigned i = 0; i < 3500 && client.status() == mp::State::Waiting; i += 10) {
        usleep(10000);
        client.update(i);
    }
    assert(client.status() == mp::State::Online);
    const auto &s = client.info();
    printf("%s | %s | %s | %u/%u\n", s.name, s.mode, s.language, s.players, s.capacity);
    client.disconnect();
}
