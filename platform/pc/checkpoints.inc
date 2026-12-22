// CGenericGameStorage. Included after the PC vehicle host to access its
// persistent state without exposing pools or runtime handles to the UI.
#include "platform/pc/checkpoints.h"
#include "platform/pc/frontend.h"
#include "platform/pc/gameplay.h"
#include "platform/save_codec.h"

void pc_menu_text(const char*,float,float,float,unsigned);
namespace checkpoints {
using namespace pc_car;
namespace {
constexpr int Slots=save::MAX_SLOTS;
char root[1024];
struct Snapshot {
    save::Progress state{};
    save::Extras extra{};
    bool campaign=false;
};
Snapshot pending;
bool loading=false,restored=false,menu=false,confirm=false,manual=false;
int cursor,previousPassed;
unsigned lastKeys,elapsed,retry;
char labels[Slots+1][64];
bool valid[Slots+1],occupied[Slots+1];
const char* notice=nullptr;
bool pathFor(char* path,size_t size,int slot,const char* suffix="") {
    if (!root[0] || unsigned(slot)>Slots) return false;
    int n=slot ? snprintf(path,size,"%s/sanopendreas_slot%d.dat%s",root,slot,suffix)
               : snprintf(path,size,"%s/sanopendreas_missions.dat%s",root,suffix);
    return n>0 && size_t(n)<size;
}
save::ReadStatus readSlot(int slot,Snapshot& data,const char* suffix="") {
    char path[1100];
    if (!pathFor(path,sizeof path,slot,suffix)) return save::ReadStatus::INVALID;
    data={};
    FILE* f=fopen(path,"rb");
    if (!f) return save::ReadStatus::MISSING;
    uint16_t header[3];
    data.campaign=fread(header,sizeof header,1,f)==1 &&
        (header[2]==ds::GMIS_VERSION_WITH_MAIN || header[2]==ds::GMIS_VERSION_WITH_TAGS);
    rewind(f);
    if (data.campaign && !campaignSave::read(f)) {
        fclose(f);
        return save::ReadStatus::INVALID;
    }
    auto result=save::decode(f,data.state,&data.extra);
    const auto& s=data.state;
    if (data.campaign && (!s.hasState || !data.extra.hasOutfit || s.numGlobals)) return save::ReadStatus::INVALID;
    if (result==save::ReadStatus::OK && s.hasState &&
        (s.clockDay>31 || s.clockMonth>12 || !world::validArea(s.area))) return save::ReadStatus::INVALID;
    return result;
}
bool offline() { return host.scene && !mp_playing() && !mp_connecting() && !mp_visible() && !pc_weapon_yolo(); }
bool safe() {
    return offline() && !(vm.hasEvents(&program) && vm.campaignBusy()) && !current().occupied && player::g.health>0 && !pc_police::detained &&
           !vm.tripBusy() && host.cut.phase!=host.cut.Playing && !vm.activePanel() && !vm.frenzy.active();
}
}
void directory(const char* dir) {
    if (!dir || snprintf(root,sizeof root,"%s",dir)>=int(sizeof root)) root[0]=0;
    loading=campaignSave::pending=false;
    reset();
}
void reset() {
    campaignSave::mismatch=false;
    restored=menu=confirm=manual=false;
    lastKeys=elapsed=retry=0;
    previousPassed=0;
    notice=nullptr;
}
bool write(int slot) {
    char tmp[1100],path[1100];
    if (campaignSave::mismatch || !safe() || !pathFor(path,sizeof path,slot) || !pathFor(tmp,sizeof tmp,slot,".tmp")) return false;
    Snapshot data{};
    auto& s=data.state;
    // Preserve campaign-only fields on a DS import. PCDRIVE has no MAIN
    // variable table, entry-exit export, taxi or vigilante mission state.
    if (restored && vm.usesBuffer(&program)) s=pending.state;
    const auto& p=player::g;
    s.hasState=true;
    s.x=p.x; s.y=p.y; s.z=p.z; s.heading=p.heading; s.area=world::area();
    s.money=p.money; s.health=host.getPlayerHealth(); s.armour=scm::player_rules::points(p.armour);
    s.maxHealth=p.maxHealth; s.maxArmour=p.maxArmour; s.fitness=p.fitness;
    s.fat=p.fat; s.muscle=p.muscle; s.highFade=p.highFade;
    s.wantedLevel=host.wantedLevel();
    s.learnedStyles=vm.learnedStyles();
    s.style=vm.rules().playerCombat.style;
    s.moves=vm.rules().playerCombat.moves;
    s.gangWars=vm.rules().gangWars;
    int passed=host.getIntStat(147);
    s.missionsPassed=passed<0 ? 0 : passed>150 ? 150 : passed;
    scm::ClockSnapshot clock{};
    host.readClock(clock);
    s.clockH=clock.hour; s.clockM=clock.minute; s.clockDay=clock.day; s.clockMonth=clock.month;
    host.pickups.save(s.pickups);
    memcpy(s.cars,host.bays.stored,sizeof s.cars);
    memcpy(s.tuning,host.bays.tuning,sizeof s.tuning);
    memcpy(s.jumps,vm.events.done,sizeof s.jumps);
    data.extra.clothes=vm.outfit();
    data.extra.hasOutfit=1;
    scm::Clothes defaults{};
    defaults.init(s.highFade);
    bool full=s.money<0 || memcmp(&defaults,&data.extra.clothes,sizeof defaults)!=0;
    s.equippedSlot=0;
    for (int i=0;i<save::NUM_WEAPON_SLOTS;i++) {
        s.weaponType[i]=s.weaponAmmo[i]=0;
        int t=host.weaponInSlot(1,i);
        if (t<=0) continue;
        s.weaponType[i]=t;
        int n=host.getCharWeaponAmmo(1,t);
        if (n>32767) full=true;
        s.weaponAmmo[i]=n>32767 ? 32767 : n;
        data.extra.ammo[i]=n;
        if (t==host.getCharWeapon(1)) s.equippedSlot=i;
    }
    // PCDRIVE globals contain transient handles and spawn coordinates.
    const bool campaign=vm.hasEvents(&program);
    if (!campaign && !vm.usesBuffer(&program)) {
        for (unsigned off=8;off+4<=vm.globalSpaceSize() && off<=65535;off+=4) {
            int value=vm.globalInt(off);
            if (!value) continue;
            if (s.numGlobals==save::MAX_SAVED_GLOBALS) return false;
            s.globals[s.numGlobals++]={uint16_t(off),value};
        }
    }
    Snapshot check{};
    const bool written=campaign ? campaignSave::write(tmp,s,data.extra)
                                : save::encode(fopen(tmp,"wb"),s,full ? &data.extra : nullptr);
    if (!written ||
        readSlot(slot,check,".tmp")!=save::ReadStatus::OK || !check.state.hasState ||
        rename(tmp,path)!=0) {
        remove(tmp);
        return false;
    }
    return true;
}
static void apply(const Snapshot& data) {
    const auto& s=data.state;
    auto& p=player::g;
    host.setIntStat(147,s.missionsPassed);
    previousPassed=s.missionsPassed;
    p.money=s.money;
    if (!s.hasState) return;
    host.setArea(s.area);
    host.restoreClock({s.clockH,s.clockM,0,s.clockDay,s.clockMonth,int(host.scene->clock.weekday)});
    pc_walk_restart(host.scene,s.x,s.y,s.z,s.heading);
    p.maxHealth=fmaxf(s.maxHealth,s.health); p.maxArmour=fmaxf(s.maxArmour,s.armour);
    p.health=s.health; p.armour=s.armour; p.fitness=s.fitness;
    p.fat=s.fat; p.muscle=s.muscle; p.highFade=s.highFade;
    vm.restoreStyles(s.learnedStyles,s.style,s.moves);
    host.setWanted(s.wantedLevel,false);
    host.pickups.restore(s.pickups);
    memcpy(host.bays.stored,s.cars,sizeof s.cars);
    memcpy(host.bays.tuning,s.tuning,sizeof s.tuning);
    memcpy(vm.events.done,s.jumps,sizeof s.jumps);
    vm.events.done[8]&=63;
    memcpy(jump.seen,vm.events.done,sizeof s.jumps);
    jump.completed=0;
    for (int i=0;i<70;i++) jump.completed+=(s.jumps[i/8]>>(i%8))&1;
    jump.found=jump.completed;
    vm.enableGangWars(s.gangWars);
    scm::Clothes clothes{};
    clothes.init(s.highFade);
    const bool full=data.extra.hasOutfit==1;
    vm.restoreOutfit(full ? data.extra.clothes : clothes);
    scm::Inventory gear{};
    for (int i=0;i<save::NUM_WEAPON_SLOTS;i++) {
        int t=s.weaponType[i];
        if (t>0 && scm::Inventory::supported(t))
            gear.give(t,full ? data.extra.ammo[i] : s.weaponAmmo[i]);
    }
    gear.selected=s.weaponType[s.equippedSlot]>0 && gear.has(s.weaponType[s.equippedSlot]) ? s.weaponType[s.equippedSlot] : 0;
    pc_scm::applyGear(gear,true);
    if (!data.campaign && !vm.hasEvents(&program) && !vm.usesBuffer(&program)) {
        for (unsigned off=8;off+4<=vm.globalSpaceSize() && off<=65535;off+=4) vm.setGlobalInt(off,0);
        for (int i=0;i<s.numGlobals;i++) {
            auto word=s.globals[i];
            if (word.offset>=8 && !(word.offset%4) && unsigned(word.offset)+4<=vm.globalSpaceSize())
                vm.setGlobalInt(word.offset,word.value);
        }
    }
}
bool load(int slot) {
    loading=readSlot(slot,pending)==save::ReadStatus::OK;
    campaignSave::pending=loading && pending.campaign;
    return loading;
}
void startup() {
    if (loading && offline()) { apply(pending); restored=true; }
    loading=false;
}
void browse(bool saving) {
    menu=saving; cursor=saving ? 1 : 0;
    confirm=false; notice=nullptr;
    Snapshot data{};
    for (int i=cursor;i<=Slots;i++) {
        auto result=readSlot(i,data);
        occupied[i]=result!=save::ReadStatus::MISSING;
        valid[i]=result==save::ReadStatus::OK;
        const auto& s=data.state;
        if (valid[i]) snprintf(labels[i],sizeof labels[i],"%02u:%02u    $%d    Missions %u",
                               s.clockH,s.clockM,int(s.money),s.missionsPassed);
        else snprintf(labels[i],sizeof labels[i],"%s",occupied[i] ? "Invalid save" : "Empty");
    }
}
void touch(unsigned slot) {
    if (slot>Slots || (menu && !slot)) return;
    if (int(slot)!=cursor) { confirm=false; notice=nullptr; }
    cursor=int(slot);
}
bool input(unsigned keys) {
    if (keys&FRONT_BACK) {
        if (confirm) { confirm=false; return false; }
        if (menu) { menu=false; vm.returnedFromMenu(); }
        return false;
    }
    if (keys&(FRONT_UP|FRONT_DOWN)) {
        int first=menu ? 1 : 0;
        cursor+=keys&FRONT_UP ? -1 : 1;
        if (cursor<first) cursor=Slots;
        if (cursor>Slots) cursor=first;
        confirm=false; notice=nullptr;
    }
    if (!(keys&FRONT_OK)) return false;
    if (!menu) {
        if (valid[cursor] && load(cursor)) return true;
        notice="No readable save in this slot";
        return false;
    }
    if (campaignSave::mismatch) { notice="Different MAIN script. Save disabled"; return false; }
    if (!safe()) { notice="Save on foot outside a mission event"; return false; }
    if (occupied[cursor] && !confirm) { confirm=true; notice=nullptr; return false; }
    confirm=false;
    if (!write(cursor)) { notice="Save failed. Check storage"; return false; }
    menu=false;
    vm.returnedFromMenu();
    return true;
}
void draw(float width) {
    const float left=width*.5f-262;
    auto rect=[&](float x,float y,float w,float h,unsigned colour) {
        glDisable(GL_TEXTURE_2D);
        glColor3ub(colour>>16,colour>>8,colour);
        glRectf(left+x,y,left+x+w,y+h);
    };
    rect(0,30,524,480,0x0d1721);
    rect(0,30,524,4,0x67ddbb);
    pc_menu_text(menu ? "SAVE GAME" : "LOAD GAME",left+22,49,22,0xffc670);
    for (int i=menu ? 1 : 0;i<=Slots;i++) {
        float y=94+39*(i-(menu ? 1 : 0));
        char name[16]="Auto";
        if (i) snprintf(name,sizeof name,"Slot %d",i);
        if (cursor==i) {
            rect(12,y,500,35,0x263e50);
            rect(12,y,4,35,0x67ddbb);
        }
        pc_menu_text(name,left+24,y+5,16,cursor==i ? 0x67ddbb : 0xb6c9d8);
        pc_menu_text(labels[i],left+136,y+5,16,valid[i] ? 0xffffff : 0x96a8b9);
    }
#ifdef __ANDROID__
    const char* hint="Tap a slot    Tap outside to go back";
#elif defined(__vita__)
    const char* hint="Up / Down     Cross Select     Circle Back";
#elif defined(__3DS__) || defined(PC_PORTMASTER) || defined(__SWITCH__)
    const char* hint="Up / Down     A Select     B Back";
#else
    const char* hint="Up / Down     Enter Select     Esc Back";
#endif
    const char* help=notice ? notice : confirm ? "Confirm again to overwrite" : hint;
    pc_menu_text(help,left+23,467,15,notice || confirm ? 0xffc670 : 0xb6c9d8);
    if (menu) vm.saveMenuShown();
}
bool active() { return menu; }
void request() { if (offline()) manual=true; }
bool step(unsigned ms) {
    if (!offline()) { menu=manual=false; return false; }
    unsigned held=(pc_pad_value(0,8) || pc_pad_value(0,1)<-60 ? FRONT_UP : 0) |
                  (pc_pad_value(0,9) || pc_pad_value(0,1)>60 ? FRONT_DOWN : 0) |
                  (pc_pad_value(0,16) ? FRONT_OK : 0) | (pc_pad_value(0,17) ? FRONT_BACK : 0);
    unsigned edge=held&~lastKeys;
    lastKeys=held;
    if (menu) { input(edge); return true; }
    if ((manual || vm.saveMenuRequested()) && host.cut.phase!=host.cut.Playing && !vm.tripBusy()) {
        manual=false;
        browse(true);
        return true;
    }
    if (campaignSave::mismatch || !root[0] || !driveActive()) return false;
    elapsed+=ms;
    retry=retry>ms ? retry-ms : 0;
    int passed=host.getIntStat(147);
    if (!retry && (passed>previousPassed || elapsed>=300000) && safe() && !host.wantedLevel() &&
        vm.rules().processWorld && !vm.fade().alpha && !player::inAir() && !player::isSwimming()) {
        if (write(0)) { elapsed=0; previousPassed=passed; }
        else retry=30000;
    }
    return false;
}
}
extern "C" void pc_request_save() { checkpoints::request(); }
