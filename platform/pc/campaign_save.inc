// CTheScripts::Save/Load. Only MAIN threads at mission boundaries have
// stable instruction addresses. PCDRIVE owns a separate, fresh word bank.
namespace campaignSave {
constexpr unsigned GlobalBytes=43808; // SA 1.0, includes the initial GOTO
struct Script {
    char name[12];
    uint32_t ip,wake,stack[scm::MAX_STACK_DEPTH];
    int32_t locals[scm::MAX_LOCAL_VARS+scm::MAX_TIMERS];
    uint8_t depth,condition,andOr,returns;
};
struct Record {
    uint32_t magic;
    uint16_t version,count;
    uint32_t fingerprint,bytes,flag,time;
    char last[9],reserved[3];
    int32_t stats[343];
    float floats[256];
    int32_t globals[(GlobalBytes-8)/4];
    Script scripts[scm::MAX_THREADS-1];
    uint32_t payloadCRC;
    scm::Vm::Tags tags;
    uint32_t crc;
};
// Keep the 53 KiB snapshot off handheld stacks. Slot browsing and writing
// never run while a load is pending.
Record record;
bool pending=false,mismatch=false;
uint32_t fingerprint;

bool identify(const char* path,bool resume) {
    if (vm.globalSpaceSize()!=GlobalBytes) return false;
    FILE* f=fopen(path,"rb");
    if (!f) return false;
    uint8_t block[4096];
    uint32_t hash=2166136261u;
    size_t total=0;
    while (size_t n=fread(block,1,sizeof block,f)) {
        total+=n;
        for (size_t i=0;i<n;i++) hash=(hash^block[i])*16777619u;
    }
    bool ok=!ferror(f) && total==vm.header().fileSize;
    fclose(f);
    fingerprint=hash;
    if (!ok || !resume) return ok;
    if (record.fingerprint!=hash || record.bytes!=vm.globalSpaceSize()) return false;
    auto valid=[](uint32_t ip) { return ip>=vm.header().mainEntry && ip<vm.header().mainSize; };
    for (unsigned i=0;i<record.count;i++) {
        const auto& s=record.scripts[i];
        if (!valid(s.ip)) return false;
        for (unsigned j=0;j<s.depth;j++) if (!valid(s.stack[j])) return false;
    }
    return true;
}

bool capture() {
    if (vm.globalSpaceSize()!=GlobalBytes || vm.campaignBusy()) return false;
    auto& r=record;
    memset(&r,0,sizeof r);
    r.magic=save::MAGIC;
    r.version=ds::GMIS_VERSION_WITH_TAGS;
    r.tags=vm.tags();
    r.bytes=GlobalBytes;
    r.fingerprint=fingerprint;
    r.time=vm.scriptTime();
    r.flag=vm.missionFlagOffset();
    memcpy(r.last,vm.lastMission(),sizeof r.last);
    memcpy(r.stats,host.intStats,sizeof r.stats);
    memcpy(r.floats,host.floatStats,sizeof r.floats);
    memcpy(r.globals,vm.globalSpace()+8,sizeof r.globals);
    for (int i=0;i<scm::MAX_THREADS;i++) {
        const auto& t=*vm.thread(i);
        if (!t.active || t.streamSlot!=-1 || t.mapScript!=scm::Thread::None) continue;
        if (t.baseIp || t.isMission || t.sceneTicket || t.skipArmed || t.switchRemaining ||
            t.localCount!=scm::MAX_LOCAL_VARS+scm::MAX_TIMERS || r.count>=scm::MAX_THREADS-1) return false;
        auto& s=r.scripts[r.count++];
        memcpy(s.name,t.name,sizeof s.name);
        s.ip=t.ip; s.wake=t.wakeTimeMs; s.depth=t.stackDepth;
        s.condition=t.condResult; s.andOr=t.andOrState; s.returns=t.mainReturns;
        memcpy(s.stack,t.stack,sizeof s.stack);
        memcpy(s.locals,t.locals,sizeof s.locals);
    }
    return r.count && !strcmp(r.scripts[0].name,"main");
}

bool write(const char* path,const save::Progress& state,const save::Extras& extra) {
    if (!capture()) return false;
    save::RecordV14 data{};
    save::pack(data,state,&extra);
    record.payloadCRC=data.crc;
    record.crc=save::crc32(&record,offsetof(Record,crc));
    FILE* f=fopen(path,"wb");
    if (!f) return false;
    bool ok=fwrite(&record,sizeof record,1,f)==1 && fwrite(&data,sizeof data,1,f)==1;
    return fclose(f)==0 && ok;
}

bool read(FILE* f) {
    auto& r=record;
    uint32_t payload;
    // v15 placed its CRC immediately after payloadCRC.
    r.tags={};
    if (fread(&r,offsetof(Record,tags),1,f)!=1 || r.magic!=save::MAGIC) return false;
    const bool hasTags=r.version==ds::GMIS_VERSION_WITH_TAGS;
    if (!hasTags && r.version!=ds::GMIS_VERSION_WITH_MAIN) return false;
    const size_t bytes=hasTags ? offsetof(Record,crc) : offsetof(Record,tags);
    if ((hasTags && fread(&r.tags,sizeof r.tags,1,f)!=1) || fread(&r.crc,sizeof r.crc,1,f)!=1 ||
        r.crc!=save::crc32(&r,bytes) || r.bytes!=GlobalBytes ||
        !r.count || r.count>=scm::MAX_THREADS || r.last[8] || r.flag%4 ||
        r.flag<8 || r.flag>GlobalBytes-4 || r.globals[(r.flag-8)/4] ||
        fseek(f,offsetof(save::RecordV14,crc),SEEK_CUR) || fread(&payload,4,1,f)!=1 ||
        payload!=r.payloadCRC || fseek(f,bytes+sizeof r.crc,SEEK_SET)) return false;
    for (unsigned i=0;i<r.count;i++) {
        const auto& s=r.scripts[i];
        if (s.name[11] || s.depth>scm::MAX_STACK_DEPTH || s.condition>1) return false;
    }
    for (float value:r.floats) if (!isfinite(value)) return false;
    return !strcmp(r.scripts[0].name,"main");
}

bool restore() {
    auto& r=record;
    for (unsigned off=8;off<GlobalBytes;off+=4) vm.setGlobalInt(off,r.globals[(off-8)/4]);
    memcpy(host.intStats,r.stats,sizeof r.stats);
    memcpy(host.floatStats,r.floats,sizeof r.floats);
    vm.resumeClockAndMission(r.time,r.flag,r.last);
    vm.restoreStoryRelationships();
    vm.restoreTags(r.tags);
    for (unsigned i=0;i<r.count;i++) {
        const auto& s=r.scripts[i];
        auto* t=vm.resumeMainThread(s.ip,s.name);
        if (!t) return false;
        t->wakeTimeMs=s.wake; t->stackDepth=s.depth;
        t->condResult=s.condition; t->andOrState=s.andOr; t->mainReturns=s.returns;
        memcpy(t->stack,s.stack,sizeof s.stack);
        memcpy(t->locals,s.locals,sizeof s.locals);
    }
    return true;
}
}
