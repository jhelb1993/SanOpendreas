#include "platform/pc/script_audio.h"
// CAEMP3BankLoader for the original PC SFX archives. Read only requested
// mono PCM16 samples. Handles stay stable for virtual and physical voices.
#include "audio/aebankloader.h"
#include <platform/files.h>
#include "platform/timing.h"
#include "mem/mem.h"
#include <string.h>
#include <limits.h>

namespace aebank {
namespace {
constexpr unsigned Header=4804, Limit=16*1024*1024;
struct Bank {
    unsigned pack,offset,size,count;
    bool checked,preloaded;
};
struct Entry {
    uint16_t bank,id;
    aehw::Sample sample;
};
Bank banks[1024];
FILE* packs[16];
Entry entries[512];
// Keep mission reads separate from the lifetime-pinned effects queue.
// Four 11-sample banks, dialogue and events can overlap.
constexpr int MissionBase=512, MissionCount=64;
struct Clip {
    Entry entry;
    unsigned refs,age;
    bool pending;
} clips[MissionCount];
unsigned clockId,waiting;
int victim(bool reuseEmpty=true) {
    int oldest=-1;
    for (int i=0;i<MissionCount;i++) {
        const auto& c=clips[i];
        if (!c.age) { if (reuseEmpty) return i; continue; }
        if (c.refs || c.pending || aesound::usesSample(MissionBase+i)) continue;
        if (oldest<0 || c.age<clips[oldest].age) oldest=i;
    }
    return oldest;
}

unsigned requested,processed,preloadBytes;
Stats state;
bool ready;
void discard(Clip& c) {
    if (c.entry.sample.data) {
        state.bytes-=c.entry.sample.bytes;
        --state.resident;
        ++state.evictions;
        mem::free(const_cast<void*>(c.entry.sample.data));
    }
    c={};
}

unsigned word(const uint8_t* p) { return p[0]|(unsigned(p[1])<<8); }
unsigned dword(const uint8_t* p) { return word(p)|(word(p+2)<<16); }
bool read(const Bank& b,unsigned offset,void* data,size_t size) {
    FILE* f=packs[b.pack];
    const uint64_t pos=uint64_t(b.offset)+offset;
    return f && pos<=LONG_MAX && !fseek(f,long(pos),SEEK_SET) && fread(data,1,size,f)==size;
}
bool load(Entry& e) {
    if (int(e.id)>=numSounds(e.bank)) return false;
    const Bank& b=banks[e.bank];
    uint8_t rec[16];
    if (!read(b,4+12*e.id,rec,sizeof rec)) return false;
    const unsigned start=dword(rec),end=e.id+1u<b.count ? dword(rec+12) : b.size;
    if (start>=end || end>b.size || (end-start)%2) return false;
    while (end-start>Limit-state.bytes) {
        int i=victim(false);
        if (i<0 || !clips[i].age) return false;
        discard(clips[i]);
    }
    const unsigned bytes=end-start;
    auto* pcm=static_cast<int16_t*>(mem::alloc(bytes,mem::TAG_AUDIO));
    if (!pcm) { ++state.oom; return false; }
    if (!read(b,Header+start,pcm,bytes)) { mem::free(pcm); return false; }
#if __BYTE_ORDER__ == __ORDER_BIG_ENDIAN__
    for (unsigned i=0;i<bytes/2;i++) pcm[i]=int16_t(word(reinterpret_cast<uint8_t*>(pcm+i)));
#endif
    auto& s=e.sample;
    s.data=pcm;
    s.bytes=bytes;
    s.numSamples=bytes/2;
    s.loopStart=dword(rec+4)<s.numSamples ? int32_t(dword(rec+4)) : -1;
    s.rate=word(rec+8) ? word(rec+8) : 22050;
    s.headroom=int16_t(word(rec+10));
    ++state.resident;
    ++state.loads;
    state.bytes+=bytes;
    return true;
}
}

void releaseSamples() {
    for (auto& c:clips) discard(c);
    clockId=waiting=0;
    for (unsigned i=0;i<requested;i++) {
        mem::free(const_cast<void*>(entries[i].sample.data));
        entries[i]={};
    }
    for (auto& f:packs) { if (f) fclose(f); f=nullptr; }
    for (auto& b:banks) b={};
    ready=false;
    state={};
    requested=processed=preloadBytes=0;
}

void init() {
    FILE* names=files::open("game:/audio/CONFIG/PakFiles.dat","rb");
    FILE* lookup=files::open("game:/audio/CONFIG/BankLkup.dat","rb");
    if (names && lookup) {
        for (auto& f:packs) {
            char name[53]{};
            if (fread(name,1,52,names)!=52) break;
            if (strcmp(name,"GENRL") && strcmp(name,"FEET") && strcmp(name,"PAIN_A") && strcmp(name,"SCRIPT") &&
                strcmp(name,"SPC_EA") && strcmp(name,"SPC_FA") && strcmp(name,"SPC_GA") &&
                strcmp(name,"SPC_NA") && strcmp(name,"SPC_PA")) continue;
            char path[80];
            snprintf(path,sizeof path,"game:/audio/sfx/%s",name);
            f=files::open(path,"rb");
        }
        for (auto& b:banks) {
            uint8_t rec[12];
            if (fread(rec,1,12,lookup)!=12) break;
            if (rec[0]>=16 || !packs[rec[0]] || dword(rec+8)>UINT_MAX-Header) continue;
            b={rec[0],dword(rec+4),dword(rec+8),0,false,false};
            if (b.size) ready=true;
        }
    }
    if (names) fclose(names);
    if (lookup) fclose(lookup);
}

bool available() { return ready; }
int numSounds(uint16_t bank) {
    if (bank>=1024 || !banks[bank].size) return -1;
    auto& b=banks[bank];
    if (!b.checked) {
        b.checked=true;
        uint8_t data[2];
        if (read(b,0,data,sizeof data)) {
            int n=int16_t(word(data));
            if (n<=400) b.count=n<0 ? 1 : n;
        }
    }
    return int(b.count);
}

int find(uint16_t bank,uint16_t id,bool queue) {
    if (bank>=1024 || !banks[bank].size) return -1;
    for (unsigned i=0;i<requested;i++)
        if (entries[i].bank==bank && entries[i].id==id) return entries[i].sample.data ? int(i) : -1;
    if (bank>=147) for (int i=0;i<MissionCount;i++) {
        const auto& c=clips[i];
        if (c.age && c.entry.bank==bank && c.entry.id==id) return c.entry.sample.data ? MissionBase+i : -1;
    }
    if (queue && requested<512) {
        entries[requested++]={bank,id,{}};
        ++state.queued;
    }
    return -1;
}
int missionSample(int bank,int id) {
    if (bank<147) return find(bank,id);
    if (bank>=1024 || !banks[bank].size || unsigned(id)>65535) return -1;
    int h=find(bank,id,false);
    if (h>=MissionBase) clips[h-MissionBase].age=++clockId;
    if (h>=0) return h;
    for (unsigned i=0;i<requested;i++)
        if (entries[i].bank==bank && entries[i].id==id) return -1;
    for (auto& c:clips)
        if (c.age && c.entry.bank==bank && c.entry.id==id) return -1;
    int i=victim();
    if (i<0) return -1;
    auto& c=clips[i];
    discard(c);
    c.entry={uint16_t(bank),uint16_t(id),{}};
    c.age=++clockId;
    c.pending=true;
    ++waiting;
    ++state.queued;
    return -1;
}
const aehw::Sample* sample(int h) {
    if (h>=MissionBase && h<MissionBase+MissionCount) {
        auto& s=clips[h-MissionBase].entry.sample;
        return s.data ? &s : nullptr;
    }
    return unsigned(h)<processed && entries[h].sample.data ? &entries[h].sample : nullptr;
}
void addRef(int h) {
    if (h>=MissionBase && h<MissionBase+MissionCount) ++clips[h-MissionBase].refs;
}
void release(int h) {
    if (h>=MissionBase && h<MissionBase+MissionCount && clips[h-MissionBase].refs) --clips[h-MissionBase].refs;
}
void pin(uint16_t b,uint16_t id) { find(b,id); }
void requestBank(uint16_t b,bool pinned) {
    const int count=numSounds(b);
    // Optional SCRIPT preloads share the resident cache with one-shot SFX.
    // Reserve the last quarter for on-demand sounds, even with modded banks.
    if (!pinned && b>=147 && count>0) {
        auto& bank=banks[b];
        if (bank.preloaded || requested+unsigned(count)>384 ||
            bank.size>Limit/4-preloadBytes || state.bytes+bank.size>Limit*3/4) return;
        preloadBytes+=bank.size;
        bank.preloaded=true;
    }
    for (int i=0;i<count;i++) find(b,i);
}
bool bankReady(uint16_t b) {
    const int count=numSounds(b);
    for (int i=0;i<count;i++) if (find(b,i,false)<0) return false;
    return count>0;
}
bool idle() { return processed==requested && !waiting; }
void service(uint32_t budgetUs) {
    const auto start=timing::ticks();
    while (!idle()) {
        if (waiting) {
            for (auto& c:clips) if (c.pending) {
                if (!load(c.entry)) ++state.failed;
                c.pending=false;
                --waiting;
                break;
            }
        } else if (!load(entries[processed++])) ++state.failed;
        --state.queued;
        if (timing::usSince(start)>=budgetUs) break;
    }
    state.serviceUs=timing::usSince(start);
}
const Stats& stats() { return state; }
}
