extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/worldcol.h"
}
#include "platform/pc/assets/lowend.h"
#include "game/collision.h"
#include "game/collision_types.h"
#include "game/player.h"
#include "game/road_props.h"
#include "game/scm_host.h"
#include "game/world.h"
#include "mem/mem.h"
#include "platform/collision_source.h"
#include <math.h>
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
struct Debris {
    world::Instance* placement;
    int id,age;
    float x,y,distance,pivot,side;
    bool loose;
};
static Debris debris[64];
static int debrisCount;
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
	if (in.area || !(fabs(in.transform[0])<4096 && fabs(in.transform[1])<4096 && fabs(in.transform[2])<4096)) return -1;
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
		fprintf(stderr,"Collision: %u models, %u exterior placements\n",matched,stats.instances);
	}
	return 1;
}

extern "C" void pc_collision_close() {
	if (!source) return;
	col::shutdown();
    debrisCount=0;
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

namespace world {
int numModels() { return source ? int(source->model_count) : 0; }
const Stats& stats() { return ::stats; }
int sectors(SectorView* out,int capacity) {
	int count=0;
	const int cx=cell(player::g.x),cy=cell(player::g.y);
	for (int y=cy-5;y<=cy+5;++y) for (int x=cx-5;x<=cx+5;++x) {
		if (unsigned(x)>=Grid || unsigned(y)>=Grid || count>=capacity) continue;
		const auto& b=buckets[y*Grid+x];
		if (!b.count) continue;
		out[count++]={placements+b.start,b.count,
		    {((x-Grid/2)*Cell+Cell/2)*16,((y-Grid/2)*Cell+Cell/2)*16,0},b.reach};
	}
	return count;
}
int area() { return 0; }
bool sectorsPending() { return false; }
bool nearSectorsPending() { return false; }
bool entityCollisionPending(float,float,float,uint16_t& ticket) { ticket=0; return false; }
bool entityCollisionModel(uint16_t) { return false; }
bool releaseRam(uint32_t,bool,bool) { return false; }
uint8_t detailFilter() { return 0; }
bool detailVisible(int) { return true; }
bool collisionEnabled(const Instance& in) { return in.area==0; }
bool uproot(const col::Near& n,roadprops::Impact& hit,int dx,int dy,int dz) {
    if (!source || n.model>=source->model_count || (!dx && !dy) || debrisCount==64) return false;
    const auto& obj=source->models[n.model];
    const int id=obj.id;
    // Additional standalone objects from generic/dynamic2.ide.
    bool crate=(id>=1355 && id<=1357) || id==1421 || id==1431 || id==1438 ||
               id==1440 || id==1441 || (id>=1448 && id<=1450) || id==1558;
    int limit=crate ? 100 : roadprops::limit(obj.name);
    if (!limit || !hit.breaks(limit,dx,dy,int(sqrtf(float(dx*dx+dy*dy+dz*dz))))) return false;
    int x=cell(n.pos[0]/4096.),y=cell(n.pos[1]/4096.);
    if (unsigned(x)>=Grid || unsigned(y)>=Grid) return false;
    auto& bucket=buckets[y*Grid+x];
    for (int i=0;i<bucket.count;i++) {
        auto& in=placements[bucket.start+i];
        if (in.model!=n.model || memcmp(in.pos,n.pos,sizeof n.pos)) continue;
        if (in.area) return true;
        float speed=hypotf(hit.vx,hit.vy);
        if (!speed) return false;
        in.area=1; // Retire just this exterior placement from subsequent gathers.
        auto& item=debris[debrisCount++];
        item={&in,id,0,hit.vx/speed,hit.vy/speed,fminf(5,speed*.003f),
              (n.pos[2]/32.f-n.lo[2])/128.f,hit.vy*dx>hit.vx*dy ? 1.f : -1.f,limit==100};
        if (hit.resistance<limit) hit.resistance=limit;
        return true;
    }
    return false;
}
}

// The exterior grid contains only IPL geometry until the PC SCM host lands.
namespace scm_host {
bool objectIgnoresVehicle(int,int) { return false; }
bool objectSolid(int) { return false; }
bool objectContact(int,int,float,int,int) { return false; }
}

namespace pc_car {
void stepProps() {
    for (int i=debrisCount-1;i>=0;i--) {
        auto& d=debris[i];
        const auto* p=d.placement->pos;
        if (++d.age<60*20 || hypotf(p[0]/4096.f-player::g.x,p[1]/4096.f-player::g.y)<110) continue;
        d.placement->area=0;
        d=debris[--debrisCount];
    }
}
}

extern "C" int pc_prop_pose(const ipl_instance* in,float* pose) {
    for (int i=0;i<debrisCount;i++) {
        const auto& d=debris[i];
        if (in->model!=d.id) continue;
        auto* p=d.placement->pos;
        if (lround(in->transform[0]*4096)!=p[0] || lround(in->transform[1]*4096)!=p[1] ||
            lround(in->transform[2]*4096)!=p[2]) continue;
        float t=fminf(1,d.age/48.f);
        float travel=d.loose ? d.distance*t*(2-t) : 0;
        // Deflect loose objects away from the centre of the bonnet.
        float side=d.loose ? fminf(2,travel*.65f)*d.side : 0;
        pose[0]=d.x*travel-d.y*side;
        pose[1]=d.y*travel+d.x*side;
        pose[2]=d.loose ? 3*t*(1-t) : 0;
        pose[3]=d.loose ? 360*t : 90*t*t;
        pose[4]=-d.y; pose[5]=-d.x;
        pose[6]=d.loose ? 0 : d.pivot;
        return 1;
    }
    return 0;
}
