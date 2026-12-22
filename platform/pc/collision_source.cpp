#include "platform/pc/placement_query.h"
#include "platform/pc/script_world.h"
#include "platform/pc/online_world.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/worldcol.h"
}
#include "platform/pc/assets/lowend.h"
#include "game/collision.h"
#include "game/collision_types.h"
#include "game/player.h"
#include "platform/pc/roadside.h"
#include "game/world.h"
#include "mem/mem.h"
#include "platform/collision_source.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int Grid=64, Cell=128;
struct Bucket { int start, count, reach; };
struct Record {
	uint8_t* data;
	col::ModelIndex info;
	int next;
};
static original_world* source;
static Record* records;
static int heads[4096];
static Bucket buckets[Grid*Grid];
static world::Instance* placements;
static world::Stats stats;
static size_t pack, cursor;
static unsigned matched;

unsigned hashName(const char* p) {
	unsigned v=0;
	for (;*p;++p) v=v*33+(*p | 32);
	return v%4096;
}

bool readArchive(const img_entry& e) {
	mem::Scratch scratch;
	auto* data=(uint8_t*)scratch.alloc(e.size);
	if (!data || !gamefiles_read_range(&source->files,pack,(uint32_t)e.offset,e.offset>>32,e.size,data)) return false;
	worldcol_entry* entries=nullptr;
	size_t n=0;
	if (!worldcol_parse_archive(data,e.size,&entries,&n)) return true;
	bool ok=true;
	for (size_t j=0;j<n && ok;++j) {
		const auto& item=entries[j];
		if (item.length<sizeof(col::Model) || item.length>UINT32_MAX) continue;
		for (int i=heads[hashName(item.name)];i>=0;i=records[i].next) {
			auto& r=records[i];
			if (r.data || strcasecmp(source->models[i].name,item.name)) continue;
			r.data=(uint8_t*)mem::alloc(item.length,mem::TAG_COL);
			if (!r.data) { ok=false; break; }
			memcpy(r.data,item.record,item.length);
			r.info={unsigned(i+1),uint32_t(item.length),item.radius,UINT16_MAX};
			++matched;
		}
	}
	worldcol_free_archive(entries,n);
	return ok;
}

int cell(double coord) { return int(floor(coord/Cell))+Grid/2; }

int bucketFor(const ipl_instance& in) {
	if (!(fabs(in.transform[0])<4096 && fabs(in.transform[1])<4096 && fabs(in.transform[2])<4096)) return -1;
	return cell(in.transform[1])*Grid+cell(in.transform[0]);
}

bool makeGrid() {
	for (size_t i=0;i<source->instance_count;++i) {
		const int b=bucketFor(source->instances[i]);
		if (b>=0) ++buckets[b].count;
	}
	size_t total=0;
	for (auto& b:buckets) {
		b.start=total;
		total+=b.count;
		b.count=0;
	}
	placements=(world::Instance*)mem::zalloc(total*sizeof(world::Instance),mem::TAG_WORLD);
	if (!placements) return false;
	for (size_t i=0;i<source->instance_count;++i) {
		const auto& in=source->instances[i];
		const int index=bucketFor(in);
		if (index<0) continue;
		const auto* obj=original_world_model(source,in.model);
		if (!obj) continue;
		const int model=obj-source->models;
		if (!records[model].info.size) continue;
		auto& b=buckets[index];
		auto& dst=placements[b.start+b.count++];
		dst.model=model;
		dst.area=in.area;
		const double* t=in.transform;
		double r[9];
		ipl_rotation(t[3],t[4],t[5],t[6],r);
		for (int j=0;j<3;++j) {
			dst.pos[j]=lround(t[j]*4096);
			dst.m[3*j]=lround(r[j*3]*4096);
			dst.m[3*j+1]=lround(r[j*3+2]*4096);
			dst.m[3*j+2]=lround(-r[j*3+1]*4096);
		}
		const int reach=Cell*12+records[model].info.radius+int(fabs(t[2])*16);
		if (reach>b.reach) b.reach=reach;
		++stats.instances;
		if (b.count==1) ++stats.sectors;
	}
	return stats.instances>0;
}
}

namespace player { State g{}; }

extern "C" int pc_collision_step(original_world* data) {
	if (!source) {
		if (!data || !data->model_count || data->model_count>=UINT16_MAX || data->instance_count>INT32_MAX) return -1;
		records=(Record*)mem::zalloc(data->model_count*sizeof(Record),mem::TAG_COL);
		if (!records) return -1;
		source=data;
		memset(heads,-1,sizeof heads);
		for (size_t i=0;i<data->model_count;++i) {
			const auto* entry=pc_find(pc_key(PC_COLLISION,"",data->models[i].name));
			if (entry && entry->size>=sizeof(col::Model) && entry->extra<=UINT16_MAX) {
				records[i].info={unsigned(i+1),entry->size,uint16_t(entry->extra),UINT16_MAX};
				++matched;
			}
			int& h=heads[hashName(data->models[i].name)];
			records[i].next=h;
			h=i;
		}
		if (matched) {
			fprintf(stderr,"Packed collision index: %u models (on demand)\n",matched);
			pack=2;
		}
	}
	for (;pack<2;++pack,cursor=0) {
		while (cursor<source->archive_count[pack]) {
			const auto& e=source->archives[pack][cursor++];
			const char* ext=strrchr(e.name,'.');
			if (ext && !strcasecmp(ext,".col")) return readArchive(e) ? 0 : -1;
		}
	}
	if (!placements) {
		if (!matched || !makeGrid() || !col::initIndex() || !col::available()) return -1;
		fprintf(stderr,"Collision: %u models, %u IPL placements\n",matched,stats.instances);
	}
	return 1;
}

extern "C" void pc_collision_close() {
	if (!source) return;
	col::shutdown();
    roadside::debrisCount=0;
	for (size_t i=0;i<source->model_count;++i) mem::free(records[i].data);
	mem::free(records);
	mem::free(placements);
	source=nullptr; records=nullptr; placements=nullptr;
	memset(buckets,0,sizeof buckets);
	stats={}; pack=cursor=matched=0;
}

namespace collision_source {
bool available() { return matched>0; }
bool index(col::ModelIndex* out,int count) {
	if (!source || size_t(count)!=source->model_count) return false;
	for (int i=0;i<count;++i) out[i]=records[i].info;
	return true;
}
bool model(const col::ModelIndex& info,col::Model* out) {
	if (!info.offset || info.offset>source->model_count) return false;
	const Record& r=records[info.offset-1];
	if (r.info.size!=info.size) return false;
	if (!r.data) {
		const auto* entry=pc_find(pc_key(PC_COLLISION,"",source->models[info.offset-1].name));
		return entry && entry->size==info.size && pc_unpack(entry,out);
	}
	memcpy(out,r.data,info.size);
	return true;
}
}

int pc_scm::placementState(int model,float x,float y,float z,float best,bool smashedOnly,int state) {
    if (!source || !placements) return state;
    roadside::Query query{x,y,z,best,smashedOnly,state};
    const float extent=sqrtf(best);
    auto bound=[](float v) { return v<=-4096 ? 0 : v>=4096 ? Grid-1 : cell(v); };
    int left=bound(x-extent),right=bound(x+extent),bottom=bound(y-extent),top=bound(y+extent);
    for (int row=bottom;row<=top;row++) for (int col=left;col<=right;col++) {
        const auto& b=buckets[row*Grid+col];
        for (int i=0;i<b.count;i++) {
            const auto& in=placements[b.start+i];
            if (source->models[in.model].id==model && query.visit(in)) return query.state;
        }
    }
    return query.state;
}

namespace world {
int numModels() { return source ? int(source->model_count) : 0; }
const Stats& stats() { return ::stats; }
int sectors(SectorView* out,int capacity) {
    return sectorsAt(out,capacity,player::g.x,player::g.y);
}
int sectorsAt(SectorView* out,int capacity,float focusX,float focusY) {
	int count=mp_game::objectSector(out,capacity);
	if (count<capacity) count+=pc_scm::objectSectors(out+count,capacity-count);
	const int cx=cell(focusX),cy=cell(focusY);
	for (int y=cy-5;y<=cy+5;++y) for (int x=cx-5;x<=cx+5;++x) {
		if (unsigned(x)>=Grid || unsigned(y)>=Grid || count>=capacity) continue;
		const auto& b=buckets[y*Grid+x];
		if (!b.count) continue;
		out[count++]={placements+b.start,b.count,
		    {((x-Grid/2)*Cell+Cell/2)*16,((y-Grid/2)*Cell+Cell/2)*16,0},b.reach};
	}
	return count;
}

bool sectorsPending() { return false; }
bool nearSectorsPending() { return false; }
bool entityCollisionPending(float,float,float,uint16_t& ticket) { ticket=0; return false; }
bool entityCollisionModel(uint16_t) { return false; }
bool releaseRam(uint32_t,bool,bool) { return false; }
uint8_t detailFilter() { return 0; }
bool detailVisible(int) { return true; }
bool collisionEnabled(const Instance& in) { return in.ipl==65535 || (visibleInArea(in.area,area()) && !mp_removed(source->models[in.model].id,
        in.pos[0]/4096.f,in.pos[1]/4096.f,in.pos[2]/4096.f)); }
bool uproot(const col::Near& n,roadprops::Impact& hit,int dx,int dy,int dz) {
    if (!source || n.model>=source->model_count) return false;
    const auto& obj=source->models[n.model];
    const int id=obj.id;
    int limit=roadside::crate(id) ? 100 : roadprops::limit(obj.name);
    if (!roadside::breaks(hit,limit,dx,dy,dz)) return false;
    int x=cell(n.pos[0]/4096.),y=cell(n.pos[1]/4096.);
    if (unsigned(x)>=Grid || unsigned(y)>=Grid) return false;
    auto& bucket=buckets[y*Grid+x];
    for (int i=0;i<bucket.count;i++) {
        auto& in=placements[bucket.start+i];
        if (in.model!=n.model || memcmp(in.pos,n.pos,sizeof n.pos)) continue;
        return roadside::retire(in,id,limit,n,hit,dx,dy);
    }
    return false;
}
}

namespace pc_car {
void stepProps() { roadside::step(player::g.x,player::g.y); }
}

extern "C" int pc_prop_pose(const ipl_instance* in,float* pose) {
    const auto* t=in->transform;
    return roadside::pose(in->model,t[0],t[1],t[2],pose);
}

int mp_game::collisionModel(int id) {
    const auto* model=source ? original_world_model(source,id) : nullptr;
    return model ? int(model-source->models) : -1;
}
