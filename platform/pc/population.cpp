#include "platform/pc/population.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/scm.h"
#include "game/player.h"
#include "game/popcycle.h"
#include "game/scm_rules.h"
#include "game/zones.h"
#include "mem/mem.h"
#include <cstdlib>
#include <cstring>
extern "C" {
#include "tools/portable/pedpack.h"
#include "tools/portable/pedscm.h"
}

namespace pc_pop {
namespace {
peddata::Zone* table;
peddata::PopRow* rows;
const sa_clock* clock;
peddata::Zone* at(float x,float y) {
    int i=table ? zones::infoAt(x,y) : -1;
    return i<0 ? nullptr : table+i;
}
}

void loadCycle(pc_world_view& view) {
    clock=&view.clock;
    uint8_t* data=nullptr;
    size_t size=0,count=0;
    if (!gamefiles_read_file(&view.world.files,"data/popcycle.dat",&data,&size)) return;
    int32_t* values=nullptr;
    if (pedpop_parse((char*)data,size,&values,&count) && count==480) {
        static_assert(sizeof(peddata::PopRow)==24);
        rows=(peddata::PopRow*)mem::alloc(count*sizeof(*rows),mem::TAG_WORLD);
        if (rows) {
            auto* bytes=(unsigned char*)rows;
            for (size_t i=0;i<count*sizeof(*rows);i++)
                bytes[i]=values[i]<0 ? 0 : values[i]>255 ? 255 : values[i];
        }
    }
    free(values);
    free(data);
}

peddata::Zone* scriptZone(const char* key) {
    int16_t bounds[4];
    int i=table ? zones::findInfo(key,bounds) : -1;
    if (i<0) return nullptr;
    auto& z=table[i];
    z.x1=bounds[0]; z.y1=bounds[1]; z.x2=bounds[2]; z.y2=bounds[3];
    return &z;
}

void loadZones(original_world& world) {
    zones::preload();
    int n=zones::infoCount();
    if (!n) return;
    table=(peddata::Zone*)mem::alloc(2*n*sizeof(*table),mem::TAG_WORLD);
    if (!table) return;
    for (int i=0;i<n;i++) {
        table[i]={};
        table[i].popType=5;
        table[i].races=15;
    }
    // Use the same initialization records as the DPED converter, without
    // starting a second SCM thread or running unrelated mission code.
    uint8_t* data=nullptr;
    size_t length=0,count=0;
    gamefiles_read_file(&world.files,"data/script/main.scm",&data,&length);
    pedscm_zone* script=nullptr;
    int32_t first,last;
    if (data && pedscm_scan(data,length,&script,&count,&first,&last)) {
        for (size_t i=0;i<count;i++) {
            auto& s=script[i];
            auto* z=scriptZone(s.label);
            if (!z) continue;
            if (s.has_population && s.population>=0 && s.population<20) z->popType=s.population;
            if (s.races>=0) z->races=s.races;
            z->dealer=s.dealer;
            memcpy(z->gang,s.gang,sizeof z->gang);
        }
    }
    memcpy(table+n,table,n*sizeof(*table));
    free(script);
    free(data);
}

void resetZones() {
    int n=zones::infoCount();
    if (table) memcpy(table,table+n,n*sizeof(*table));
}

void close() {
    mem::free(table); table=nullptr;
    mem::free(rows); rows=nullptr;
    clock=nullptr;
}

peddata::Zone* zonesTable(int& count) {
    count=table ? zones::infoCount() : 0;
    return table;
}

const peddata::Zone* currentZone() {
    return at(player::g.x,player::g.y);
}

int typeAt(float x,float y) {
    auto* z=at(x,y);
    return z ? z->popType : 5;
}

bool noCops(float x,float y) {
    auto* z=at(x,y);
    return z && z->noCops;
}

const peddata::PopRow* current() {
    if (!rows) return nullptr;
    const int type=typeAt(player::g.x,player::g.y);
    const int hour=clock->hour%24;
    return &rows[type*24+peddata::weekend(clock->weekday,hour)*12+hour/2];
}

int limit(bool lowEnd) {
    auto* row=current();
    int base=lowEnd ? 7 : pc_ped::Capacity;
    if (row && row->maxPeds<base) base=row->maxPeds;
    return pc_scm::rules().pedLimit(base,pc_ped::Capacity);
}
}
