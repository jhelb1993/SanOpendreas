#include "game/vehicle_types.h"
#include "vehicle_light.h"
#include <new>
#include <bitset>
#include "platform/pc/assets/anim_source.h"
#include "game/pedmove_core.h"
#include "platform/pc/entity_view.h"
#include "platform/pc/fight.h"
#include "src/multiplayer/hit.h"
#include "platform/pc/custom_models.h"
#include "platform/pc/parachute.h"
#include "platform/pc/preview_assets.h"
#include "platform/pc/jetpack.h"
#include "platform/pc/vehicle_pose.h"
#include "platform/pc/climb.h"
#include "platform/pc/weapons.h"
#include "platform/pc/drive_aim.h"
#include "platform/pc/weapon_pose.h"
#include "platform/pc/multiplayer.h"
#include "platform/pc/scm.h"
#include "game/scm_rules.h"
#include "game/scm_clothes.h"
#include "game/scm_objects.h"
extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/txd.h"
}
#include "game/anim.h"
#include "game/shoulders.h"
#include "platform/pc/pedestrians.h"
#include "platform/pc/gait.h"
#include "game/animstore.h"
#include "game/collision.h"
#include "game/timecycle.h"
#include "platform/pc/ground_light.h"
#include "game/player.h"
#include "mem/mem.h"
#include "src/platform/files.h"
#include <GL/gl.h>
#include "mesh_draw.h"
#ifdef __3DS__
#include "platform/3ds/visibility.h"
#include "platform/3ds/indexed.h"
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int N=anim::MAX_NODES;
// Collapse short interior edges only. A moved vertex must have no open
// edges (including UV seams), and a retained endpoint may never move again.
// Reuse original vertex indices so distant meshes follow the same skeleton.
struct SkinLod {
#ifdef __3DS__
    ctr::IndexedMesh indexed;
#else
    uint16_t* faces;
#endif
    unsigned count;
    void release() {
#ifdef __3DS__
        indexed.release();
#else
        mem::free(faces);
#endif
    }
    void build(const dff_geometry& g) {
        if (g.vertex_count>4096 || g.triangle_count<128 || g.triangle_count>8192) return;
        struct Node { uint16_t to,edges; bool fixed; };
        mem::Scratch scratch;
        auto* nodes=static_cast<Node*>(scratch.alloc(sizeof(Node)*g.vertex_count));
        auto* out=static_cast<uint16_t*>(scratch.alloc(8*g.triangle_count));
        if (!nodes || !out) return;
        for (unsigned i=0;i<g.vertex_count;i++) nodes[i]={uint16_t(i),0,false};
        unsigned present=0,kept=0;
        for (unsigned i=0;i<g.triangle_count;i++) {
            const auto* t=g.triangles+4*i;
            if (t[3]>=g.material_count || t[3]>=16) return;
            present|=1u<<t[3];
            for (int k=0;k<3;k++) {
                if (t[k]>=g.vertex_count) return;
                nodes[t[k]].edges^=t[(k+1)%3]^t[(k+2)%3];
            }
        }
        for (unsigned i=0;i<g.triangle_count;i++) {
            const auto* t=g.triangles+4*i;
            for (int k=0;k<3;k++) {
                unsigned a=t[k],b=t[(k+1)%3];
                if (nodes[a].fixed || nodes[a].edges || nodes[b].fixed) continue;
                if (g.skin->indices[4*a]!=g.skin->indices[4*b]) continue;
                auto* p=g.vertices+3*a;
                auto* q=g.vertices+3*b;
                double x=p[0]-q[0],y=p[1]-q[1],z=p[2]-q[2];
                if (x*x+y*y+z*z>.055*.055) continue;
                nodes[a].to=uint16_t(b);
                nodes[a].fixed=nodes[b].fixed=true;
            }
        }
        unsigned n=0;
        for (unsigned i=0;i<g.triangle_count;i++) {
            const auto* t=g.triangles+4*i;
            auto a=nodes[t[0]].to,b=nodes[t[1]].to,c=nodes[t[2]].to;
            if (a==b || a==c || b==c) continue;
            kept|=1u<<t[3];
            auto* face=out+4*n++;
            face[0]=a; face[1]=b; face[2]=c; face[3]=t[3];
        }
        if (kept!=present || n*10>g.triangle_count*9) return;
#ifdef __3DS__
        auto reduced=g;
        reduced.triangles=out;
        reduced.triangle_count=n;
        indexed.build(reduced,true);
        if (!indexed.count) return;
#else
        faces=static_cast<uint16_t*>(mem::alloc(n*8,mem::TAG_MODEL));
        if (!faces) return;
        memcpy(faces,out,n*8);
#endif
        count=n;
    }
};
struct Part {
#ifdef __3DS__
    ctr::IndexedMesh indexed;
#endif
	dff_model model;
	const dff_geometry* mesh;
	s32* inverse;
	float* vertices;
    float* weights;
    uint64_t poseStamp;
};
struct Outfit { const char *mesh,*dictionary,*texture; };
constexpr Outfit outfit[]={
	{"vest.dff","player_torso.txd","torso"},
	{"head.dff","player_face.txd","face"},
	{"hands.dff",nullptr,nullptr},
	{"jeans.dff","jeansdenim.txd","legs"},
	{"sneaker.dff","sneakerbincblk.txd","sneakerbincblk"}
};
static Part parts[5];
static scm::Clothes worn,requested;
static unsigned nextSlot=4;
static GLuint textures[5];
// Retain small swatches during normal loading. The player IMG is closed
// long before a multiplayer server requests a model-zero preview.
static uint8_t outfitPixels[4][preview::OutfitSide*preview::OutfitSide*4];
static anim::Skeleton skeleton;
static anim::ShoulderBones shoulders[2];
static anim::Node nodes[N];
static s32 bind[N*12],pos[N*3];
static FILE* archive;
static img_entry* entries;
static size_t count;
static int job,block=-1,current=-1;
static float lift,ticks;
static anim::Player playback,previous;
static float blendTime,blendDuration,swimLift;

static animstore::Clip* clips[PC_MOTION_COUNT];
static animstore::Clip* strikes[6][4];
static int lengths[6][4];
static int swimBlock=-1,knifeBlock=-1,grenadeBlock=-1,paraBlock=-1;

bool openArchive() {
	archive=files::open("game:/models/player.img","rb");
	uint8_t header[8];
	size_t n;
	if (!archive || fread(header,1,8,archive)!=8 || !img_index_size(header,8,&n) || n>16*1024*1024) return false;
	mem::Scratch scratch;
	auto* data=(uint8_t*)scratch.alloc(n);
	rewind(archive);
	return data && fread(data,1,n,archive)==n && img_parse_index(data,n,&entries,&count);
}

uint8_t* readEntry(mem::Scratch& scratch,const char* name,size_t& size) {
	for (size_t i=0;i<count;++i) if (!strcasecmp(entries[i].name,name)) {
		size=entries[i].size;
		if (!size || size>16*1024*1024 || fseeko(archive,entries[i].offset,SEEK_SET)) break;
		auto* data=(uint8_t*)scratch.alloc(size);
		return data && fread(data,1,size,archive)==size ? data : nullptr;
	}
	return nullptr;
}

struct Image {
	uint8_t* data=nullptr;
	uint16_t w=0,h=0;
	~Image() { free(data); } // txd_decode owns the allocation convention.
	bool load(const char* file,const char* name) {
		mem::Scratch scratch;
		size_t size;
		auto* bytes=readEntry(scratch,file,size);
		txd_texture t{};
		for (int i=0;bytes && txd_get(bytes,size,i,&t);++i)
			if (!name || !strcasecmp(t.name,name)) return txd_decode(&t,0,&data,&w,&h) && w && h;
		return false;
	}
};

bool loadTexture(int part,const char* dictionary=nullptr) {
	if (!outfit[part].dictionary) return true;
	Image base;
	if (part && dictionary) {
        if (!base.load(dictionary,nullptr)) return false;
    } else if (!base.load(outfit[part].dictionary,outfit[part].texture)) return false;
	if (part==0) {
		// CClothesBuilder::ConstructTextures. The hands also use this composite.
		Image shirt;
		if (!shirt.load(dictionary ? dictionary : "vest.txd",nullptr)) return false;
		for (unsigned y=0;y<base.h;++y) for (unsigned x=0;x<base.w;++x) {
			auto* dst=base.data+4ull*(y*base.w+x);
			const auto* src=shirt.data+4ull*((y*shirt.h/base.h)*shirt.w+x*shirt.w/base.w);
			for (int k=0;k<3;++k) dst[k]=(src[k]*src[3]+dst[k]*(255-src[3])+127)/255;
		}
	}
    GLuint texture=0;
    glGenTextures(1,&texture);
    if (!texture) return false;
    glBindTexture(GL_TEXTURE_2D,texture);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,base.w,base.h,0,GL_RGBA,GL_UNSIGNED_BYTE,base.data);
    if (glGetError()!=GL_NO_ERROR) {
        glDeleteTextures(1,&texture);
        return false;
    }
    if (textures[part]) glDeleteTextures(1,&textures[part]);
    textures[part]=texture;
	constexpr unsigned side=preview::OutfitSide;
	auto* pixels=outfitPixels[part<2 ? part : part-1];
	for (unsigned y=0;y<side;y++) for (unsigned x=0;x<side;x++)
		memcpy(pixels+4*(y*side+x),base.data+4*((y*base.h/side)*base.w+x*base.w/side),4);
    return true;
}

// HAnim push/pop flags give the skin hierarchy. Invert rigid inverse binds
// and express each bone in its parent's frame, matching the DS pose sampler.
bool makeSkeleton(const Part& part,anim::Skeleton& skeleton,anim::Node* nodes,s32* bind,s32* pos) {
	const auto& m=part.model;
	const auto& skin=*part.mesh->skin;
	if (!skin.num_bones || m.hanim_count!=skin.num_bones) return false;
	int parent=-1,stack[N],depth=0;
	for (unsigned i=0;i<skin.num_bones;++i) {
		nodes[i]={int16_t(parent),int16_t(m.hanim[i].id)};
		const double* raw=skin.inv_matrices+16*i;
		double world[12]={};
		for (int j=0;j<3;++j) for (int k=0;k<3;++k) {
			world[3*k+j]=raw[4*j+k];
			world[9+j]-=raw[12+k]*raw[4*j+k];
		}
		for (int j=0;j<12;++j) {
			double local=world[j];
			if (parent>=0) {
				const double* inv=skin.inv_matrices+16*parent;
				local=j>=9 ? inv[12+j%3] : 0;
				for (int k=0;k<3;++k) local+=world[j/3*3+k]*inv[4*k+j%3];
			}
			bind[12*i+j]=lround(local*4096);
			if (j>=9 && parent>=0) pos[3*i+j-9]=bind[12*i+j];
		}
		if (m.hanim[i].flags&2) stack[depth++]=parent;
		parent=i;
		if (m.hanim[i].flags&1) parent=depth ? stack[--depth] : -1;
	}
	skeleton={uint16_t(skin.num_bones),nodes,part.inverse,bind,pos,nullptr};
	return anim::prepare(&skeleton);
}

bool preparePart(Part& p) {
	const auto& g=*p.mesh;
	if (!g.skin || !g.vertices || !g.uvs || !g.triangles || !g.skin->num_bones ||
	    g.skin->num_bones>N || !g.skin->inv_matrices || !g.skin->indices || !g.skin->weights) return false;
	p.inverse=static_cast<s32*>(mem::alloc(g.skin->num_bones*12*sizeof(s32),mem::TAG_MODEL));
    if (!p.inverse) return false;
    for (unsigned j=0;j<g.skin->num_bones*12;++j)
		p.inverse[j]=lround(g.skin->inv_matrices[j/3*4+j%3]*4096);
	// DFF weights originate as floats. Store the exact multiplier used by
    // skinPart next to the output vertices and discard the parser's doubles.
    if (g.vertex_count>UINT32_MAX/(7*sizeof(float))) return false;
    p.vertices=static_cast<float*>(mem::alloc(sizeof(float)*7*g.vertex_count,mem::TAG_MODEL));
    if (!p.vertices) return false;
    p.weights=p.vertices+3*g.vertex_count;
    for (unsigned i=0;i<4*g.vertex_count;i++) p.weights[i]=g.skin->weights[i]/4096.f;
    free(g.skin->weights);
    g.skin->weights=nullptr;
#ifdef __3DS__
    p.indexed.build(g,true);
#endif
    return true;
}

bool loadPart(int i,Part& p,const char* mesh=nullptr,const char* dictionary=nullptr) {
	mem::Scratch scratch;
	size_t size;
	const auto* bytes=readEntry(scratch,mesh ? mesh : outfit[i].mesh,size);
	if (!bytes || !dff_parse_model(bytes,size,&p.model) || !p.model.geometry_count) return false;
	p.mesh=p.model.geometries;
	if (!preparePart(p)) return false;
	const auto& g=*p.mesh;
	if (!i && !mesh) {
		if (!makeSkeleton(p,skeleton,nodes,bind,pos)) return false;
		auto bone=[](int id) {
			for (int n=0;n<skeleton.numBones;n++) if (nodes[n].boneId==id) return n;
			return -1;
		};
		shoulders[0]={bone(302),bone(32),bone(31)};
		shoulders[1]={bone(301),bone(22),bone(21)};
	}
	if (g.skin->num_bones!=skeleton.numBones || p.model.hanim_count!=skeleton.numBones) return false;
	for (unsigned j=0;j<skeleton.numBones;++j) if (p.model.hanim[j].id!=nodes[j].boneId) return false;
	if (!mesh) for (unsigned j=0;j<g.vertex_count;++j) lift=fmaxf(lift,-g.vertices[3*j+2]);
	return loadTexture(i,dictionary);
}

// Project a soft contact shadow onto the local floor plane. A ray that
// misses the floor or hits a steep wall must not paint a floating disc.
template<class Actor> void drawShadow(const Actor& p) {
	col::Hit hit;
	if (!col::groundAt(p.x,p.y,p.z+.12f,p.z-3.f,hit) || hit.nz<.65f) return;
	const float height=fmaxf(0,p.z-hit.z);
	const float radius=.51f+height*.08f;
	const float day=timecycle::loaded() ? 1-timecycle::dayNightBalance() : 0;
	const float* sun=timecycle::vectorToSun();
	const float shift=(.23f+.32f*height)*day;
	hit.x-=sun[0]*shift; hit.y-=sun[1]*shift;
	hit.z+=shift*(sun[0]*hit.nx+sun[1]*hit.ny)/hit.nz;
	if (pc_ground::stamp(pc_ground::Ped,hit,day>0 ? atan2f(-sun[0],sun[1]) : p.heading,
	                     radius,radius*(1+.68f*day),0,0,0,(.64f+.15f*day)*(1-height/3.f))) return;
	glDisable(GL_TEXTURE_2D);
	glEnable(GL_BLEND);
	glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
	glDepthMask(GL_FALSE);
	glBegin(GL_TRIANGLE_FAN);
	glColor4f(0,0,0,.56f*(1-height/3.f));
	glVertex3f(p.x,hit.z+.018f,-p.y);
	glColor4f(0,0,0,0);
	for (int i=0;i<=24;++i) {
		const float a=i*(6.2831853f/24);
		const float x=cosf(a)*radius, y=sinf(a)*radius;
		const float slope=(hit.nx*x+hit.ny*y)/hit.nz;
		glVertex3f(p.x+x,hit.z+.018f-slope,-p.y-y);
	}
	glEnd();
	glDepthMask(GL_TRUE);
	glDisable(GL_BLEND);
}

// Adjacent avatars often share a skin and an idle pose. Compare the final
// local-space matrices, after IK, aiming, hit reactions and attachment capture.
// Each part owns its vertex buffer, including the five separate CJ pieces.
void skinPart(Part& part,const anim::Skeleton& skeleton,const s32* world) {
    static s32 previous[N*12];
    static unsigned bones;
    static uint64_t stamp;
    const size_t bytes=skeleton.numBones*12*sizeof(s32);
    if (mp_playing()) {
        if (bones!=skeleton.numBones || !stamp || memcmp(previous,world,bytes)) {
            memcpy(previous,world,bytes);
            bones=skeleton.numBones;
            ++stamp;
        } else if (part.poseStamp==stamp) {
            ++pc_visibility::crowd.reused;
            return;
        }
        part.poseStamp=stamp;
        ++pc_visibility::crowd.skinned;
    } else part.poseStamp=0;
	const auto& g=*part.mesh;
	const auto& skin=*g.skin;
	auto skel=skeleton;
	skel.invBone=part.inverse;
	s32 matrices[12*N];
	anim::skinForPart(&skel,world,matrices);
	for (unsigned i=0;i<g.vertex_count;++i) {
		float* dst=part.vertices+i*3;
		const double* v=g.vertices+i*3;
		dst[0]=dst[1]=dst[2]=0;
		for (int k=0;k<4;++k) {
			const int bone=skin.indices[4*i+k];
			const float w=part.weights[4*i+k];
			if (!w || bone>=skel.numBones) continue;
			const s32* m=matrices+bone*12;
			for (int j=0;j<3;++j) dst[j]+=w*(v[0]*m[j]+v[1]*m[j+3]+v[2]*m[j+6]+m[j+9]);
		}
	}
}

void drawPart(Part& part,GLuint texture,const anim::Skeleton& skeleton,const s32* world,
              const GLuint* materials=nullptr,const SkinLod* lod=nullptr) {
	if (world) skinPart(part,skeleton,world);
	const auto& g=*part.mesh;
#ifdef __3DS__
    if (ctr::drawSkinned(lod ? lod->indexed : part.indexed,g,part.vertices,texture,materials)) return;
#else
    // Index the deformed vertices instead of emitting every triangle corner.
    // Keep original material order and bound the scratch space for custom skins.
#ifdef __vita__
    static float uv[4096][2];
    if (mp_playing() && g.vertex_count<=4096) {
        for (unsigned i=0;i<g.vertex_count;i++) {
            uv[i][0]=g.uvs[i*2];
            uv[i][1]=g.uvs[i*2+1];
        }
#else
    if (mp_playing()) {
#endif
        static uint16_t indices[3072];
        unsigned count=0;
        glEnableClientState(GL_VERTEX_ARRAY);
        glEnableClientState(GL_TEXTURE_COORD_ARRAY);
        glVertexPointer(3,GL_FLOAT,0,part.vertices);
#ifdef __vita__
        glTexCoordPointer(2,GL_FLOAT,0,uv);
#else
        glTexCoordPointer(2,GL_DOUBLE,0,g.uvs);
#endif
        auto flush=[&]() {
            if (!count) return;
            glBindTexture(GL_TEXTURE_2D,texture);
            glDrawElements(GL_TRIANGLES,count,GL_UNSIGNED_SHORT,indices);
            count=0;
        };
        const unsigned triangles=lod ? lod->count : g.triangle_count;
        const auto* faces=lod ? lod->faces : g.triangles;
        for (unsigned i=0;i<triangles;i++) {
            const auto* tri=faces+4*i;
            if (tri[0]>=g.vertex_count || tri[1]>=g.vertex_count || tri[2]>=g.vertex_count) continue;
            if (materials && tri[3]<g.material_count && materials[tri[3]] && texture!=materials[tri[3]]) {
                flush();
                texture=materials[tri[3]];
            }
            for (int j=0;j<3;j++) indices[count++]=tri[j];
            if (count==sizeof indices/sizeof indices[0]) flush();
        }
        flush();
        glDisableClientState(GL_TEXTURE_COORD_ARRAY);
        glDisableClientState(GL_VERTEX_ARRAY);
        return;
    }
#endif
	glBindTexture(GL_TEXTURE_2D,texture);
	pc_mesh::Triangles batch(true);
	for (unsigned i=0;i<g.triangle_count;++i) {
		const auto* tri=g.triangles+4*i;
		if (tri[0]>=g.vertex_count || tri[1]>=g.vertex_count || tri[2]>=g.vertex_count) continue;
		if (materials && tri[3]<g.material_count && materials[tri[3]] && texture!=materials[tri[3]]) {
			batch.end();
			texture=materials[tri[3]];
			glBindTexture(GL_TEXTURE_2D,texture);
			batch=pc_mesh::Triangles(true);
		}
		for (int j=0;j<3;++j) {
			const auto* uv=g.uvs+2*tri[j];
			batch.uv(uv);
			batch.vertex(part.vertices+3*tri[j]);
		}
	}
	batch.end();
}
}

namespace {
// Optional vehicle groups from the existing anim.img. Load one group per job.
struct RideGroup {
    const char* file;
    const char* names[12]; // enter, exit, ride, open, shut, close (pairs)
    animstore::Clip* clip[12]{};
};
RideGroup rides[]={
    {"bikes.ifp",{"BIKEs_jumponL","BIKEs_jumponR","BIKEs_getoffLHS","BIKEs_getoffRHS","BIKEs_Ride","BIKEs_passenger"}},
    {"bmx.ifp",{"BMX_jumponL","BMX_jumponR","BMX_getoffLHS","BMX_getoffRHS","BMX_Ride",nullptr,"BMX_pedal","BMX_still"}},
    {"vortex.ifp",{"CAR_jumpin_LHS","CAR_jumpin_RHS","VORTEX_getout_LHS","VORTEX_getout_RHS"}},
    {"rustler.ifp",{"Plane_getin","Plane_getin","Plane_getout","Plane_getout"}},
    {"shamal.ifp",{"SHAMAL_getin_LHS","SHAMAL_getin_LHS","SHAMAL_getout_LHS","SHAMAL_getout_LHS"}},
    {"nevada.ifp",{"NEVADA_getin","NEVADA_getin","NEVADA_getout","NEVADA_getout"}},
    {nullptr,{nullptr,nullptr,nullptr,nullptr,"Drive_boat"}},
    {"bus.ifp",{"BUS_getin_LHS","BUS_getin_RHS","BUS_getout_LHS","BUS_getout_RHS",
        nullptr,nullptr,"BUS_open","BUS_open_RHS","BUS_close","BUS_close"}},
    {"coach.ifp",{"COACH_inL","COACH_inR","COACH_outL","COACH_outR",
        nullptr,nullptr,"COACH_opnL","COACH_opnR"}},
    {"van.ifp",{"VAN_getin_Back_LHS","VAN_getin_Back_RHS","VAN_getout_back_LHS","VAN_getout_back_RHS",
        nullptr,nullptr,"VAN_open_back_LHS","VAN_open_back_RHS",nullptr,nullptr,"VAN_close_back_LHS","VAN_close_back_RHS"}}
};
constexpr int RideCount=sizeof rides/sizeof *rides;
}
anim::Clip pc_car::vehicleClip(const Model& m,int motion,unsigned seat) {
    int index=motion==PC_ENTER_L ? 0 : motion==PC_ENTER_R ? 1 : motion==PC_EXIT_L ? 2 :
              motion==PC_EXIT_R ? 3 : motion==PC_SEATED ? (seat ? 5 : 4) : -1;
    if (m.bus() || m.vanRear(seat)) {
        auto& group=rides[m.vanRear(seat) ? 9 : m.handling.anim_group==15 ? 8 : 7];
        if (motion==PC_OPEN_L || motion==PC_OPEN_R) index=6+(motion==PC_OPEN_R);
        if (motion==PC_SHUT_L || motion==PC_SHUT_R) index=8+(motion==PC_SHUT_R);
        if (motion==PC_CLOSE_L || motion==PC_CLOSE_R) index=10+(motion==PC_CLOSE_R);
        if (index>=0 && group.clip[index]) return animstore::entry(group.clip[index]);
    }
    if (index>=0 && m.specialized()) {
        int group=m.bike() ? (m.ide.type==vehdata::VEH_BMX ? 1 : 0) : m.boat() ? (index>=4 ? 6 : 2) :
            m.rotor() ? -1 : !strcasecmp(m.ide.anims,"shamal") ? 4 : !strcasecmp(m.ide.anims,"nevada") ? 5 : 3;
        if (group>=0 && rides[group].clip[index]) return animstore::entry(rides[group].clip[index]);
    }
    return animstore::entry(clips[motion]);
}

static const char* const pedNames[]={"IDLE_stance","WALK_player","run_player","sprint_civi","jump_glide",
                             "jump_launch","jump_land","WEAPON_crouch","PLAYER_sneak",
                             "GUNCROUCHFWD","GUNCROUCHBWD",
                             "GunMove_BWD","GunMove_FWD","GunMove_L","GunMove_R",
                             "Crouch_Roll_L","Crouch_Roll_R","CLIMB_Pull","CLIMB_Stand",
                             "CLIMB_Jump","CLIMB_Jump_B","CLIMB_Stand_Finish",
                             "FALL_fall","FALL_land","FALL_collapse","KO_skid_back","getup","CAR_rollout_LHS","CAR_rollout_RHS","getup_front"};
static animstore::Clip* stops[2];
static animstore::Clip* rightLaunch;
static float nativeRate=1;
static bool nativePaused;
static const char* const stopNames[]={"RUN_STOP","RUN_STOPR"};
static unsigned gaitId;
unsigned pc_ped::activeGaitId() { return gaitId; }
static const char* const actionNames[]={
		"CAR_open_LHS","CAR_open_RHS","CAR_pullout_LHS","CAR_getin_LHS","CAR_getin_RHS",
		"CAR_closedoor_LHS","CAR_closedoor_RHS","CAR_shuffle_RHS","CAR_getout_LHS",
		"CAR_getout_RHS","CAR_close_LHS","CAR_close_RHS",
		"FIGHTIDLE","FightA_1","FightA_2","FightA_3","HIT_front","KO_skid_back",
        "knife_IDLE","knife_1","knife_2","knife_3","WEAPON_start_throw","WEAPON_throw",
        "KILL_Knife_Player","KILL_Knife_Ped_Damage","KILL_Knife_Ped_Die","Jetpack_Idle",
        "FightA_G","FALL_skydive","FALL_skydive_accel","FALL_skydive_L","FALL_skydive_R",
        "PARA_open","PARA_float","PARA_decel","PARA_steerL","PARA_steerR","PARA_land","CAR_jackedLHS","KO_skid_front"
	};
static const char* activePedName;
static float cycleSpeed(anim::Clip clip,int duration);
static float gunSpeeds[PC_GUN_RIGHT-PC_DUCK_FWD+1];
static void releasePart(Part& p) {
#ifdef __3DS__
    p.indexed.release();
#endif
    mem::free(p.inverse);
    mem::free(p.vertices);
    dff_free_model(&p.model);
    p={};
}

// CClothesBuilder. IMG filenames carry the item key even when the
// embedded texture is named "face" or "legs". Keep the old part on failure.
static const char* itemFile(uint32_t key,const char* extension) {
    for (size_t i=0;i<count;i++) {
        const char* file=entries[i].name;
        const char* dot=strrchr(file,'.');
        if (!dot || strcasecmp(dot,extension)) continue;
        char stem[25];
        memcpy(stem,file,dot-file);
        stem[dot-file]=0;
        if (scm::Clothes::key(stem)==key) return file;
    }
    return nullptr;
}

void pc_actor_outfit(const scm::Clothes& clothes) {
    requested=clothes;
    nextSlot=0;
}

unsigned pc_actor_texture_key(unsigned slot) {
    return slot<4 ? worn.parts[slot].texture : 0;
}

bool pc_actor_dress_step() {
    if (job<5) return true;
    while (nextSlot<4) {
        const unsigned slot=nextSlot++;
        const auto item=requested.parts[slot];
        auto& old=worn.parts[slot];
        if (item.texture==old.texture && item.model==old.model) continue;
        const int part=slot<2 ? slot : slot+1;
        Part replacement{};
        if (openArchive()) {
            const char* mesh=itemFile(item.model,".dff");
            const char* txd=itemFile(item.texture,".txd");
            if (mesh && txd && loadPart(part,replacement,mesh,txd)) {
                releasePart(parts[part]);
                parts[part]=replacement;
                if (!part) skeleton.invBone=parts[0].inverse;
                old=item;
            } else releasePart(replacement);
        }
        if (archive) fclose(archive);
        archive=nullptr;
        img_free(entries);
        entries=nullptr;
        return nextSlot==4;
    }
    return true;
}

extern "C" int pc_actor_step() {
    if (!job) worn.init(false);
	if (!job && !openArchive()) return -1;
	if (job<5) {
		if (!loadPart(job,parts[job])) { fprintf(stderr,"Player part unavailable: %s\n",outfit[job].mesh); return -1; }
		++job;
		return 0;
	}
	if (job==5) {
		fclose(archive); archive=nullptr;
		img_free(entries); entries=nullptr;
		if (block<0) block=animstore::openFile("game:/anim/ped.ifp");
		if (block<0) return -1;
        static_assert(sizeof pedNames/sizeof *pedNames==PC_TREAD);
        for (int i=0;i<PC_TREAD;++i) {
			clips[i]=animstore::acquire(block,pedNames[i]);
			if (!clips[i]) { fprintf(stderr,"Missing clip %s\n",pedNames[i]); return -1; }
		}
        rightLaunch=animstore::acquire(block,"JUMP_launch_R");
        for (int i=0;i<2;i++) stops[i]=animstore::acquire(block,stopNames[i]);
        for (int i=PC_DUCK_FWD;i<=PC_GUN_RIGHT;i++) {
            auto clip=animstore::entry(clips[i]);
            gunSpeeds[i-PC_DUCK_FWD]=cycleSpeed(clip,anim::objectDuration(clip));
        }
		++job;
		return 0;
	}
	if (job==6) {
		if (swimBlock<0) swimBlock=animstore::openArchive("swim.ifp");
		const char* names[]={"Swim_Tread","Swim_Breast","SWIM_crawl",
                             "Swim_Dive_Under","Swim_Under","Swim_Glide"};
        static_assert(sizeof names/sizeof *names==PC_SEATED-PC_TREAD);
		for (int i=PC_TREAD;i<PC_SEATED;i++) {
			if (swimBlock>=0) clips[i]=animstore::acquire(swimBlock,names[i-PC_TREAD]);
		}
		if (!clips[PC_TREAD]) clips[PC_TREAD]=animstore::acquire(block,"Swim_Tread");
		clips[PC_SEATED]=animstore::acquire(block,"CAR_sit");
		++job;
		return 0;
	}
	const auto& names=actionNames;
	static_assert(sizeof names/sizeof *names==PC_MOTION_COUNT-PC_OPEN_L);
	if (job<7+PC_MOTION_COUNT-PC_OPEN_L) {
		int i=job++-7;
		int motion=PC_OPEN_L+i;
        int archive=block;
        if (motion>=PC_KNIFE_IDLE && motion<=PC_KNIFE_DOWN) {
            bool grenade=motion==PC_WINDUP || motion==PC_THROW;
            int& index=grenade ? grenadeBlock : knifeBlock;
            if (index<0) index=animstore::openArchive(grenade ? "grenade.ifp" : "knife.ifp");
            archive=index;
        }
        if (motion>=PC_SKYDIVE && motion<=PC_PARA_LAND) {
            if (paraBlock<0) paraBlock=animstore::openArchive("parachute.ifp");
            archive=paraBlock;
        }
        if (archive>=0) clips[motion]=animstore::acquire(archive,names[i]);
        if (!clips[motion] && motion>=PC_KNIFE_IDLE) fprintf(stderr,"Missing animation %s\n",names[i]);
		return 0;
	}
    constexpr int firstStyle=7+PC_MOTION_COUNT-PC_OPEN_L;
    constexpr int firstRide=firstStyle+5;
    if (job<firstRide) {
        int group=1+job++-firstStyle;
        const auto& style=pc_fight::styles[group];
        int source=style.archive ? animstore::openArchive(style.archive) : block;
        for (int i=0;i<4;i++) if (style.names[i]) {
            auto* name=strchr(style.names[i],':')+1;
            auto* c=source<0 ? nullptr : animstore::acquire(source,name);
            anim::Player sample{};
            if (c && anim::play(sample,&skeleton,animstore::entry(c))) {
                strikes[group][i]=c;
                lengths[group][i]=sample.duration;
            } else fprintf(stderr,"Missing fight clip %s\n",name);
        }
        return 0;
    }
    if (job<firstRide+RideCount) {
        auto& group=rides[job++-firstRide];
        const int source=group.file ? animstore::openArchive(group.file) : block;
        if (source>=0) for (unsigned i=0;i<sizeof group.names/sizeof *group.names;i++) if (group.names[i])
            group.clip[i]=animstore::acquire(source,group.names[i]);
        return 0;
    }
	if (current<0) {
		pc_actor_tick(PC_IDLE,0);
		fprintf(stderr,"Player: %u bones, 5 parts, lift %.2f\n",skeleton.numBones,lift);
	}
	return current>=0 ? 1 : -1;
}

int pc_fight::active() {
    if (player::g.weaponType) return 0;
    return index(mp_playing() ? mp_game::radarSession().fightingStyle : pc_scm::rules().playerCombat.style);
}
anim::Clip pc_fight::clip(int group,int step) {
    auto* c=strikes[group][step];
    return animstore::entry(c ? c : clips[step==3 ? PC_FIGHT : PC_PUNCH1+step]);
}
int pc_fight::duration(int group,int step) {
    return lengths[group][step];
}
extern "C" int pc_actor_motion() { return current; }
extern "C" float pc_actor_phase() {
	return playback.duration ? float(playback.time)/playback.duration : 0;
}

// Read the native locomotion or combat playback cursor (0611/0613/061A).
extern "C" float pc_actor_query(int op,const char* name) {
    if (!name || current<0 || !activePedName || strcasecmp(activePedName,name)) return 0;
    if (op==0x0611) return 1;
    if (op==0x0613) return pc_actor_phase();
    if (op==0x061a) return playback.duration*1000.f/60;
    return 0;
}

// CPlayerPed::SetRealMoveAnim keeps the same foot phase across gait changes.
// Convert the IFP root displacement per cycle to seconds per metre.
static float cycleSpeed(anim::Clip clip,int duration) {
    s32 a[3],b[3],q[4];
    if (!duration || !anim::clipRootStart(clip,a) || !anim::clipRootPose(clip,duration,b,q)) return 0;
    float metres=hypotf(float(b[0]-a[0]),float(b[1]-a[1]))/4096.f;
    return metres>.1f ? 60.f*metres/duration : 0;
}
float pc_ped::strideRate(const anim::Player& pose) {
    float speed=cycleSpeed(pose.clip,pose.duration);
    return speed>0 ? 1.f/speed : 0;
}
float pc_weapons::gunStrideSpeed(int motion) {
    if (motion<PC_DUCK_FWD || motion>PC_GUN_RIGHT || !clips[motion]) return 0;
    return gunSpeeds[motion-PC_DUCK_FWD];
}
// Crouch rolls are one-shot clips. Apply the authored XY delta to the
// collision body, leaving vertical translation to the animated root.
bool pc_weapons::rollDelta(int motion,int frame,float& side,float& forward) {
    if (motion!=PC_ROLL_LEFT && motion!=PC_ROLL_RIGHT &&
        motion!=PC_ROLLOUT_L && motion!=PC_ROLLOUT_R) return false;
    if (!clips[motion]) return false;
    auto clip=animstore::entry(clips[motion]);
    s32 a[3],b[3],q[4];
    if (frame>=anim::objectDuration(clip) || !anim::clipRootPose(clip,frame,a,q) ||
        !anim::clipRootPose(clip,frame+1,b,q)) return false;
    side=(b[0]-a[0])/4096.f;
    forward=(b[1]-a[1])/4096.f;
    return true;
}
static anim::Player alternatePose;
static int alternateSlot=-1, alternateMovement=-1;
static pc_ped::Motion alternateMotion;
float pc_ped::nativeAnimation(int op,const char* name,float value) {
    if (!pc_actor_query(0x0611,name)) return 0;
    switch (op) {
    case 0x0393: nativeRate=fminf(16,fmaxf(0,value)); break;
    case 0x0612: nativePaused=value==0; break;
    case 0x0614:
        anim::setTime(playback,int(fminf(1,fmaxf(0,value))*playback.duration));
        ticks=0;
        if (alternateSlot>=0) anim::setTime(alternatePose,lroundf(pc_actor_phase()*alternatePose.duration));
        break;
    default: return pc_actor_query(op,name);
    }
    return 0;
}

static bool isGait(int motion) {
    return motion==PC_SNEAK || (motion>=PC_WALK && motion<=PC_SPRINT) || (motion>=PC_DUCK_FWD && motion<=PC_GUN_RIGHT);
}
extern "C" unsigned pc_actor_tick(int movement,float seconds) {
    if (nextSlot<4) pc_actor_dress_step();
    if (unsigned(movement)>=PC_MOTION_COUNT) return 0;
	if (!clips[movement] && movement>=PC_FIGHT) movement=PC_IDLE;
	if (!clips[movement] && movement>=PC_SEATED) {
		current=-1;
		playback.duration=playback.time=1;
		return 0;
	}
	if (!clips[movement]) movement=clips[PC_TREAD] ? PC_TREAD : PC_IDLE;
    auto clip=animstore::entry(clips[movement]);
    if (movement>=PC_FIGHT && movement<=PC_PUNCH3)
        clip=pc_fight::clip(pc_fight::active(),movement==PC_FIGHT ? 3 : movement-PC_PUNCH1);
    const char* name=movement<PC_TREAD ? pedNames[movement] : nullptr;
    if (movement==PC_STOMP || movement==PC_JACKED || movement==PC_FALL_BACK) name=actionNames[movement-PC_OPEN_L];
    if (movement>=PC_FIGHT && movement<=PC_KNIFE_DOWN) {
        name=actionNames[movement-PC_OPEN_L];
        if (movement<=PC_PUNCH3) {
            const int group=pc_fight::active(),step=movement==PC_FIGHT ? 3 : movement-PC_PUNCH1;
            const char* key=pc_fight::styles[group].names[step];
            if (key && strikes[group][step]) name=strchr(key,':')+1;
        }
    }
    unsigned nextId=0;
    // CTaskSimpleJump::StartLaunchAnim chooses the takeoff foot once.
    if (movement==PC_LAUNCH) {
        bool right=current==PC_LAUNCH && gaitId==1198;
        if (current>=PC_WALK && current<=PC_SPRINT && blendTime<.7f*blendDuration) {
            right=pedmove::launchRight(pc_actor_phase());
        }
        nextId=1197;
        if (right && rightLaunch) {
            nextId=1198;
            name="JUMP_launch_R";
            clip=animstore::entry(rightLaunch);
        }
    }
    int stop=-1;
    if (movement<=PC_SPRINT) {
        static constexpr unsigned playerIds[]={1189,1266,1231,1246};
        nextId=playerIds[movement];
        const auto cycle=pc_ped::gaitClip(mp_game::gaitSkin(),movement);
        if (cycle.clip) {
            clip=cycle.clip;
            name=cycle.name;
            nextId=cycle.id;
        }
        // CPlayerPed::SetRealMoveAnim brakes on the leading foot. Keep the
        // one-shot interruptible and skip it on zero-time resets and spawns.
        if (movement==PC_IDLE && seconds>0) {
            if (current==PC_SPRINT) stop=pc_actor_phase()>=.5f ? 1 : 0;
            else if ((gaitId==1234 || gaitId==1235) && playback.time<playback.duration)
                stop=int(gaitId)-1234;
            if (stop>=0 && stops[stop]) {
                clip=animstore::entry(stops[stop]);
                name=stopNames[stop];
                nextId=1234+stop;
            }
        }
    }
    float pedalRate=0;
    if (movement>=PC_SEATED && movement<=PC_CLOSE_R && (mp_playing() || pc_car::current().exists)) {
        const auto& c=pc_car::current();
        clip=pc_car::vehicleClip(pc_car::modelFor(c.type),movement,
            movement==PC_SEATED && mp_playing() ? mp_game::seat() : c.doorSeat);
        if (movement==PC_SEATED && pc_car::modelFor(c.type).ide.type==vehdata::VEH_BMX &&
            !(mp_playing() ? mp_game::seat() : c.doorSeat)) {
            const int pose=c.power>0 ? 6 : fabsf(c.speed)<.25f ? 7 : 4;
            if (rides[1].clip[pose]) {
                clip=animstore::entry(rides[1].clip[pose]);
                name=rides[1].names[pose];
                if (pose==6) pedalRate=fminf(1.8f,.65f+fabsf(c.speed)*.085f);
            }
        }
    }
    static float stride=0;
    const bool gait=isGait(movement);
    if (movement!=current || playback.clip.data!=clip.data) {
        const float phase=gait && isGait(current) ? pc_ped::stridePhase(playback,ticks) : 0;
		previous=playback;
		blendTime=current<0 || current>=PC_SEATED || movement>=PC_SEATED ? 0.f :
            pedmove::transitionTime(current==PC_IDLE,movement==PC_RUN || movement==PC_SPRINT);
		if (current>=0 && (movement!=PC_DOWN && current!=PC_DOWN) &&
            (movement<PC_SEATED || (movement>=PC_FIGHT && movement<=PC_KNIFE_DOWN)) &&
            (current<PC_SEATED || (current>=PC_FIGHT && current<=PC_KNIFE_DOWN)) &&
            (movement>=PC_FIGHT || current>=PC_FIGHT))
            blendTime=.125f;
        blendDuration=blendTime;
        if (!anim::play(playback,&skeleton,clip)) return 0;
        activePedName=name;
        gaitId=nextId;
		playback.extractRoot=movement<PC_OPEN_L || movement>=PC_FIGHT;
		playback.loop=(movement<PC_OPEN_L && movement!=PC_LAUNCH && movement!=PC_LAND && movement!=PC_DIVE &&
                       movement!=PC_ROLL_LEFT && movement!=PC_ROLL_RIGHT &&
                       (movement<PC_PLANT || movement>PC_GETUP_FRONT) &&
                       (movement<PC_PULL_UP || movement>PC_CLIMB_FINISH)) || movement==PC_FIGHT || movement==PC_KNIFE_IDLE || movement==PC_JETPACK ||
                       (movement>=PC_SKYDIVE && movement<PC_PARA_LAND && movement!=PC_PARA_OPEN);
        // Ordinary PED cycles run at their authored rate, even online.
        if (gaitId==1234 || gaitId==1235) playback.loop=false;
        stride=movement>=PC_DUCK_FWD && movement<=PC_GUN_RIGHT ? pc_ped::strideRate(playback) : 0;
        ticks=pc_ped::resumeStride(playback,phase);
        current=movement;
        nativePaused=false;
        nativeRate=1;
	}
	// Keep the mouth above the surface as the body rotates into a stroke.
	const float target=movement==PC_CRAWL || movement==PC_BREAST ? .22f : 0.f;
	swimLift+=(target-swimLift)*fminf(1.f,seconds*16.f);
	const float maxRate=movement==PC_DUCK_FWD || movement==PC_DUCK_BACK ? 1.f : 1.6f;
    if (pedalRate) playback.loop=true;
    if (!nativePaused) ticks+=60*seconds*(pedalRate ? pedalRate : nativeRate)*(gait && stride>0 ? fminf(maxRate,player::g.speed*stride) : 1.f);
    const int start=playback.time;
    if (ticks>=1) anim::advance(playback,int(ticks));
	if (blendTime>0) {
		anim::advance(previous,int(ticks));
		blendTime=fmaxf(0,blendTime-seconds);
	}
	// 09C7 reuses resident skins without loading from disk in the frame loop.
    int model=mp_playing() ? 0 : pc_scm::rules().playerModel;
    int slot=model && movement<PC_SEATED ? pc_ped::loadedSkin(model) : -1;
    if (slot>=0) {
        auto m=movement==PC_IDLE ? pc_ped::Idle : movement==PC_WALK ? pc_ped::Walk : pc_ped::Run;
        if (movement>=PC_SPRINT && (slot!=alternateSlot || movement!=alternateMovement)) {
            if (pc_ped::bindAnimation(slot,alternatePose,playback.clip)) {
                alternatePose.extractRoot=true;
                anim::setTime(alternatePose,playback.time);
            } else slot=-1;
        } else if (slot!=alternateSlot || movement!=alternateMovement) {
            pc_ped::animate(slot,m,alternatePose,true);
            anim::setTime(alternatePose,lroundf(pc_actor_phase()*alternatePose.duration));
        } else if (ticks>=1) anim::advance(alternatePose,int(ticks));
        alternateMotion=m;
    }
    alternateSlot=slot;
    alternateMovement=movement;
    ticks-=int(ticks);
    if (!gait) return 0;
    // CPed::PlayFootSteps, measured after any transition remapped the cursor.
    const bool duck=movement==PC_DUCK_FWD || movement==PC_DUCK_BACK || movement==PC_SNEAK;
    return pedmove::contacts<int>(start,playback.time,playback.duration,duck ? int(pedmove::DuckStepDelay*60) : 0);
}

// The climb controller already moves the feet to the ledge in world space.
// Discard the second vertical displacement baked into the pull, stand and vault clips.
static void sampleBody(const anim::Skeleton* rig,anim::Player& pose,anim::Local* out) {
    anim::sampleLocal(rig,pose,out);
    if (pose.rootNode>=0 && pose.clip &&
        (pose.clip.data==animstore::entry(clips[PC_PULL_UP]).data || pose.clip.data==animstore::entry(clips[PC_STAND_UP]).data ||
         pose.clip.data==animstore::entry(clips[PC_VAULT]).data))
        out[pose.rootNode].t[2]=rig->bonePos[pose.rootNode*3+2];
}

// Compose an independent idle snapshot. The live animation cursor is
// untouched, and the renderer skins the mesh again before its next draw.
const dff_geometry* preview::playerPart(int part,const float*& vertices,uint8_t*& texture) {
    if (unsigned(part)>=5 || !parts[part].mesh || !clips[PC_IDLE]) return nullptr;
    static s32 pose[N*12];
    if (!part) {
        anim::Player idle{};
        if (!anim::play(idle,&skeleton,animstore::entry(clips[PC_IDLE]))) return nullptr;
        anim::Local local[N];
        sampleBody(&skeleton,idle,local);
        const anim::Local* layer=local;
        const s32 full=4096;
        anim::blendWorld(&skeleton,&layer,&full,1,pose);
        anim::shoulderBoneRotation(pose,shoulders);
    }
    auto& piece=parts[part];
    skinPart(piece,skeleton,pose);
    vertices=piece.vertices;
    texture=outfitPixels[part==2 ? 0 : part<2 ? part : part-1];
    return piece.mesh;
}

// Sample the other movement axis at the same foot phase. Keep the
// upper-body weapon overlay independent of the direction of travel.
static void diagonal(const anim::Skeleton& rig,const anim::Player& pose,anim::Local* out,float travel) {
    if (!travel || !pose.duration) return;
    float x=-sinf(travel),y=cosf(travel);
    if (fabsf(x)<.01f || fabsf(y)<.01f) return;
    int horizontal=x<0 ? PC_GUN_LEFT : PC_GUN_RIGHT;
    int longitudinal=y<0 ? PC_GUN_BACK : PC_GUN_FWD;
    if (!clips[horizontal] || !clips[longitudinal]) return;
    auto side=animstore::entry(clips[horizontal]),front=animstore::entry(clips[longitudinal]);
    bool strafe=pose.clip.data==side.data;
    if (!strafe && pose.clip.data!=front.data) return;
    // Recover the input weights from the velocity and per-clip stride.
    float sx=pc_weapons::gunStrideSpeed(horizontal),sy=pc_weapons::gunStrideSpeed(longitudinal);
    if (sx<=0 || sy<=0) return;
    x=fabsf(x)/sx;
    y=fabsf(y)/sy;
    int weight=lroundf(4096*(strafe ? y : x)/(x+y));
    anim::Player other{};
    if (!anim::play(other,&rig,strafe ? front : side)) return;
    anim::setTime(other,(pose.time*other.duration+pose.duration/2)/pose.duration);
    anim::overlayRotations(&rig,other,&out,1,weight);
    s32 root[3];
    if (pose.rootNode>=0 && anim::rootTranslation(other,&rig,other.time,root)) {
        auto& z=out[pose.rootNode].t[2];
        z+=((root[2]-z)*weight)>>12;
    }
}

// Rotate an entire subtree by the shortest arc from a to b.
static void rotateJoint(const anim::Skeleton& rig,s32* world,int joint,const float* a,const float* b,float weight=1) {
    auto* origin=world+12*joint+9;
    float aa=0,bb=0,ab=0;
    for (int k=0;k<3;k++) {
        aa+=a[k]*a[k]; bb+=b[k]*b[k]; ab+=a[k]*b[k];
    }
    float norm=sqrtf(aa*bb);
    if (norm<1 || norm+ab<1) return;
    float axis[3];
    for (int k=0;k<3;k++) {
        int i=(k+1)%3,j=(k+2)%3;
        axis[k]=(a[i]*b[j]-a[j]*b[i])/norm;
    }
    // Scale the angle, not the bone vectors, to preserve limb length.
    if (weight<1) {
        const float sine=sqrtf(axis[0]*axis[0]+axis[1]*axis[1]+axis[2]*axis[2]);
        if (sine<.00001f) return;
        const float angle=atan2f(sine,ab/norm)*weight;
        const float scale=sinf(angle)/sine;
        for (float& v:axis) v*=scale;
        ab=norm*cosf(angle);
    }
    for (int n=joint;n<rig.numBones;n++) {
        int p=n;
        while (p>joint) p=rig.nodes[p].parent;
        if (p!=joint) continue;
        for (int row=0;row<4;row++) {
            auto* v=world+12*n+row*3;
            float r[3],dot=0;
            for (int k=0;k<3;k++) {
                r[k]=v[k]-(row==3 ? origin[k] : 0);
                dot+=r[k]*axis[k];
            }
            for (int k=0;k<3;k++) {
                int i=(k+1)%3,j=(k+2)%3;
                v[k]=lroundf(r[k]*ab/norm+axis[i]*r[j]-axis[j]*r[i]+
                    axis[k]*dot*norm/(norm+ab))+(row==3 ? origin[k] : 0);
            }
        }
    }
}

// Apply the impulse to a single HAnim subtree, leaving locomotion running.
static void bulletReaction(const pc_ped::State* state,const anim::Skeleton& rig,s32* world) {
    float weight=0;
    unsigned part=0;
    if (mp_playing()) part=mp_game::hitReaction(state,weight);
    else if (state && state->upperHit && state->health) {
        weight=state->upperHit/12.f;
        part=3;
    }
    if (!part) return;
    constexpr int tags[]={2,1,32,22,41,51,4};
    int tag=tags[part-3];
    const float up[]={0,0,4096};
    const float tilt[]={part==5 || part==7 ? -850.f : part==6 || part==8 ? 850.f : 0.f,
        part==9 ? -1300.f : part==4 ? -250.f : -640.f,4096};
    for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==tag) {
        rotateJoint(rig,world,i,up,tilt,weight);
        return;
    }
}
static void pointJoint(const anim::Skeleton& rig,s32* world,int joint,int end,const float* target,float weight=1) {
    const auto* origin=world+12*joint+9;
    float a[3],b[3];
    for (int k=0;k<3;k++) {
        a[k]=world[12*end+9+k]-origin[k];
        b[k]=target[k]-origin[k];
    }
    rotateJoint(rig,world,joint,a,b,weight);
}

static void reachWrist(const anim::Skeleton& rig,s32* world,int hand,const float* target,int iterations) {
    const auto* wrist=world+12*hand+9;
    for (int step=0;step<iterations;step++) {
        if (step && fabsf(wrist[0]-target[0])+fabsf(wrist[1]-target[1])+fabsf(wrist[2]-target[2])<8) break;
        int joint=rig.nodes[hand].parent;
        if (joint>=0 && (step&1)) joint=rig.nodes[joint].parent;
        if (joint<0) break;
        pointJoint(rig,world,joint,hand,target);
    }
}

// Solve the two-link triangle in the animated bend plane. Let the
// clavicle follow an otherwise unreachable grip by up to 9 cm.
static void solveLimb(const anim::Skeleton& rig,s32* world,int end,const float* target,const float* pole=nullptr,float weight=1) {
    const int middle=rig.nodes[end].parent;
    if (middle<0) return;
    const int start=rig.nodes[middle].parent;
    if (start<0) return;
    const int collar=rig.nodes[start].parent;
    const auto* base=world+start*12+9;
    const auto* mid=world+middle*12+9;
    const auto* tip=world+end*12+9;
    float upper2=0,lower2=0,dist2=0;
    for (int i=0;i<3;i++) {
        const float a=mid[i]-base[i],b=tip[i]-mid[i],d=target[i]-base[i];
        upper2+=a*a; lower2+=b*b; dist2+=d*d;
    }
    const float reach=sqrtf(upper2)+sqrtf(lower2),dist=sqrtf(dist2);
    if (reach<10 || dist<1) return;
    if (collar>=0 && dist>reach && (rig.nodes[collar].boneId==21 || rig.nodes[collar].boneId==31)) {
        float goal[3];
        const float follow=fminf(369.f,dist-reach)/dist;
        for (int i=0;i<3;i++) goal[i]=base[i]+follow*(target[i]-base[i]);
        pointJoint(rig,world,collar,start,goal,weight);
    }
    float axis[3],bend[3],proj=0,len2=0;
    for (int i=0;i<3;i++) {
        axis[i]=target[i]-base[i];
        len2+=axis[i]*axis[i];
        bend[i]=pole ? pole[i]*4096 : mid[i]-base[i];
        proj+=bend[i]*axis[i];
    }
    if (len2<1) return;
    float bend2=0;
    for (int i=0;i<3;i++) {
        bend[i]-=axis[i]*proj/len2;
        bend2+=bend[i]*bend[i];
    }
    const float d=fminf(reach,sqrtf(len2));
    const float along=(upper2-lower2+d*d)/(2*d);
    const float scale=sqrtf(fmaxf(0,upper2-along*along)/fmaxf(1,bend2));
    float goal[3];
    for (int i=0;i<3;i++) goal[i]=base[i]+axis[i]*along/sqrtf(len2)+bend[i]*scale;
    pointJoint(rig,world,start,middle,goal,weight);
    pointJoint(rig,world,middle,end,target,weight);
}

// CPedIK::PointGunInDirection. Keep the IFP torso, with elbows below and outside the grip.
// Align the weapon's local X axis with the shot and keep the support hand
// on the fore-end of two-handed weapons.
// CTaskSimpleLookAt. Rotate the skull around its animated pivot without
// replacing the body animation or steering the actor.
static void scriptGaze(const anim::Skeleton& rig,s32* world,float yaw,float pitch) {
    if ((!yaw && !pitch) || !rig.invBone) return;
    for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==5) {
        const auto* forward=rig.invBone+i*12;
        const auto* basis=world+i*12;
        float face[3]{};
        for (int j=0;j<3;j++) for (int k=0;k<3;k++)
            face[j]+=forward[k]*(basis[3*k+j]/4096.f);
        const float gaze[]={-sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),sinf(pitch)};
        rotateJoint(rig,world,i,face,gaze);
        break;
    }
}
static void playerGaze(const anim::Skeleton& rig,s32* world) {
    float yaw,pitch;
    pc_scm::playerLook(yaw,pitch);
    scriptGaze(rig,world,yaw,pitch);
}

static void aimArms(const anim::Skeleton& rig,s32* world,int weapon,float pitch,float kick,bool twin,float weight,float seatYaw=0) {
    if (weight<=0 || !pc_weapons::magazine(weapon)) return;
    int right=-1,left=-1,chest=-1,neck=-1,head=-1,spine=-1;
    for (int i=0;i<rig.numBones;i++) {
        if (rig.nodes[i].boneId==2) spine=i;
        if (rig.nodes[i].boneId==3) chest=i;
        if (rig.nodes[i].boneId==4) neck=i;
        if (rig.nodes[i].boneId==5) head=i;
        if (rig.nodes[i].boneId==24) right=i;
        if (rig.nodes[i].boneId==34) left=i;
    }
    if (right<0) return;
    // Camera and wrist share the same shot clock. Keep the eyes on the
    // intended target while the barrel rises and the elbow absorbs travel.
    const float look=fminf(.85f,fmaxf(-.85f,pitch));
    pitch=fminf(1.25f,fmaxf(-1.45f,pitch-3.f*kick));
    const float dir[]={0,cosf(pitch),-sinf(pitch)};
    // weapon.dat assigns the Micro Uzi and Tec-9 to the one-handed
    // Colt group. Silenced and Python brace the shooting hand instead.
    const bool brace=weapon==23 || weapon==24;
    const bool launcher=weapon==35 || weapon==36;
    const bool heavy=weapon==37 || weapon==38;
    const bool both=brace || weapon==25 || weapon==27 || weapon==29 ||
                    (weapon>=30 && weapon<=38 && weapon!=32);
    // CTaskSimpleUseGun::AimGun uses arm IK for sidearms and directs
    // the upper torso for long guns. Keep the head over the neck while
    // looking down the sights, independently of the idle head tilt.
    const float upAxis[]={0,0,4096};
    if (both && chest>=0) {
        const float lean[]={0,sinf(look*.55f),cosf(look*.55f)};
        rotateJoint(rig,world,chest,upAxis,lean,weight);
    }
    if (neck>=0 && head>=0 && rig.invBone) {
        // The neck-to-head offset bends forward when crouching. It is not
        // the face direction. Transform bind-space +X by the head skin
        // matrix and pivot at the skull, leaving the neck translation intact.
        const auto* forward=rig.invBone+head*12;
        const auto* basis=world+head*12;
        float face[3]{};
        for (int j=0;j<3;j++) for (int k=0;k<3;k++)
            face[j]+=forward[k]*(basis[3*k+j]/4096.f);
        const float gaze[]={0,cosf(look*.85f),-sinf(look*.85f)};
        rotateJoint(rig,world,head,face,gaze,weight);
    }
    auto pointArm=[&](int wrist,float sign) {
        int elbow=rig.nodes[wrist].parent;
        int shoulder=elbow<0 ? -1 : rig.nodes[elbow].parent;
        if (shoulder<0) return;
        auto* base=world+12*shoulder+9;
        // Keep a pistol in line with the firing shoulder. Pull long guns
        // inward so the other hand can still reach the fore-end.
        const float reach=(brace ? .47f : heavy ? .19f : launcher ? .26f : both ? .29f : .565f)-.85f*kick;
        const float rise=heavy ? -.28f : launcher ? -.025f : both ? .055f : .085f;
        float target[]={brace ? base[0]*.18f : both ? base[0]*.6f : base[0]+sign*.045f*4096,
                        base[1]+4096*(reach*dir[1]-rise*dir[2]),
                        base[2]+4096*(reach*dir[2]+rise*dir[1])};
        const float outward[]={both ? .55f : sign*.85f,dir[2],-dir[1]};
        solveLimb(rig,world,wrist,target,outward,weight);
        auto* hand=world+12*wrist;
        float barrel[]={float(hand[0]),float(hand[1]),float(hand[2])};
        rotateJoint(rig,world,wrist,barrel,dir,weight);
        // The weapon DFF uses +X along the barrel and +Z toward the sights.
        // Resolve roll as well, including an upside-down hand during blends.
        // Rotate around the current barrel while the arm is still rising.
        const float dot=sign*(hand[2]*dir[1]-hand[1]*dir[2])/(4096.f*4096.f);
        const float up[]={-dot*hand[0],-sign*dir[2]-dot*hand[1],sign*dir[1]-dot*hand[2]};
        const float top[]={float(hand[6]),float(hand[7]),float(hand[8])};
        if (top[1]*up[1]+top[2]*up[2]<-4000) {
            const float side[]={4096,0,0};
            rotateJoint(rig,world,wrist,top,side,weight);
            rotateJoint(rig,world,wrist,side,up,weight);
        } else rotateJoint(rig,world,wrist,top,up,weight);
    };
    pointArm(right,1);
    if (twin && left>=0) pointArm(left,-1);
    auto* hand=world+12*right;
    if (both && left>=0) {
        // Offsets in the firing wrist's local frame. Leave room for the
        // palm between the wrist joint and the stock, including at steep aim.
        float forward=.235f, height=.015f;
        switch (weapon) {
        case 23: case 24: forward=-.025f; height=-.035f; break;
        case 25: case 27: forward=.245f; height=.035f; break;
        case 29: forward=.145f; height=.02f; break;
        case 35: case 36: forward=.125f; height=.049f; break;
        case 37: forward=.18f; height=.025f; break;
        case 38: forward=.23f; height=.025f; break;
        }
        float grip[3],fingers[3];
        for (int k=0;k<3;k++) {
            grip[k]=hand[9+k]+forward*hand[k]+height*hand[6+k]+(brace ? .085f : .06f)*hand[3+k];
            fingers[k]=hand[k]-(brace ? 1.1f : .55f)*hand[3+k]+.25f*hand[6+k];
        }
        const float support[]={-.45f,dir[2],-dir[1]};
        solveLimb(rig,world,left,grip,support,weight);
        const auto* wrist=world+12*left;
        const float axis[]={float(wrist[0]),float(wrist[1]),float(wrist[2])};
        rotateJoint(rig,world,left,axis,fingers,weight);
    }
    // Keep hips in the seat. Share the turn between spine, chest and arms.
    if (seatYaw && spine>=0 && chest>=0) {
        const float turn=fminf(1.65f,fmaxf(-1.65f,seatYaw))*weight;
        auto swivel=[&](int joint,float angle) {
            const float forward[]={0,4096,0},to[]={-sinf(angle),cosf(angle),0};
            rotateJoint(rig,world,joint,forward,to);
        };
        swivel(spine,.45f*turn);
        swivel(chest,.55f*turn);
        const float extra=seatYaw*weight-turn;
        if (extra) {
            auto arm=[&](int hand) {
                int elbow=rig.nodes[hand].parent;
                if (elbow>=0 && rig.nodes[elbow].parent>=0)
                    swivel(rig.nodes[elbow].parent,extra);
            };
            arm(right);
            if (both && left>=0) arm(left);
        }
    }
}
// The drive-by clip already turns the torso. Correct only the gun arm
// from its authored barrel direction to the actual firing ray.
static void aimSeat(const anim::Skeleton& rig,s32* world,float pitch,float yaw,float weight) {
    for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==24) {
        int elbow=rig.nodes[i].parent;
        int arm=elbow>=0 ? rig.nodes[elbow].parent : -1;
        if (arm<0) return;
        auto* hand=world+12*i;
        float barrel[]={float(hand[0]),float(hand[1]),float(hand[2])};
        float dir[]={-sinf(yaw)*cosf(pitch),cosf(yaw)*cosf(pitch),-sinf(pitch)};
        rotateJoint(rig,world,arm,barrel,dir,weight);
        return;
    }
}

static void plantHands(const anim::Skeleton& rig,s32* world,float height) {
    const auto& p=player::g;
    const float c=cosf(p.heading),s=sinf(p.heading);
    for (int side=0;side<2;side++) {
        player::Grip grip;
        const float w=player::climbGrip(side,grip);
        if (w<=0) continue;
        int hand=0;
        while (hand<rig.numBones && rig.nodes[hand].boneId!=(side ? 34 : 24)) ++hand;
        if (hand==rig.numBones) continue;
        const float x=grip.x-p.x,y=grip.y-p.y;
        float target[]={(x*c+y*s)*4096,(y*c-x*s)*4096,(grip.z-p.z-height)*4096};
        const auto* wrist=world+12*hand+9;
        for (int k=0;k<3;k++) target[k]=wrist[k]+w*(target[k]-wrist[k]);
        solveLimb(rig,world,hand,target);
    }
}

// CPedIK slope adjustment. Keep the animated stride and move only the
// supporting legs to their own COL surfaces. Never move the physics body.
static void plantFeet(const anim::Skeleton& rig,s32* world,float height) {
    if (player::isDown() || player::inAir() || player::isSwimming() || player::isClimbing() ||
        !((current>=PC_IDLE && current<=PC_SPRINT) || (current>=PC_DUCK && current<=PC_GUN_RIGHT)
          || current==PC_PLANT || current==PC_LAND || current==PC_FIGHT)) return;
    const auto& p=player::g;
    const float c=cosf(p.heading),s=sinf(p.heading);
    struct Support { int bone; float dz,normal[3]; } feet[2]{};
    int count=0;
    float pelvis=0;
    bool adjust=false;
    for (int n=0;n<rig.numBones && count<2;n++) {
        if (rig.nodes[n].boneId!=43 && rig.nodes[n].boneId!=53) continue;
        const auto* ankle=world+n*12+9;
        const float x=ankle[0]/4096.f,y=ankle[1]/4096.f;
        const float weight=fminf(1,(.32f-height-ankle[2]/4096.f)/.15f);
        if (weight<=0) continue;
        col::Hit floor{};
        if (!col::groundAt(p.x+c*x-s*y,p.y+s*x+c*y,p.z+.34f,p.z-.32f,floor) || floor.nz<.65f) continue;
        const float dz=(floor.z-p.z)*weight;
        if (fabsf(dz)>=.008f || floor.nz<=.9998f) adjust=true;
        feet[count++]={n,dz,{(c*floor.nx+s*floor.ny)*weight,
            (c*floor.ny-s*floor.nx)*weight,1+(floor.nz-1)*weight}};
        pelvis=fminf(pelvis,fmaxf(-.14f,dz));
    }
    if (!adjust) return;
    const int drop=lroundf(pelvis*4096);
    for (int n=0;n<rig.numBones;n++) world[n*12+11]+=drop;
    for (int i=0;i<count;i++) {
        const auto& foot=feet[i];
        const auto* ankle=world+foot.bone*12+9;
        const float goal[]={float(ankle[0]),float(ankle[1]),ankle[2]+4096*foot.dz-drop};
        const float up[]={0,0,1};
        // Undo knee-induced foot pitch before applying the ground normal.
        int toe=foot.bone+1;
        while (toe<rig.numBones && rig.nodes[toe].parent!=foot.bone) ++toe;
        float direction[3]{};
        if (toe<rig.numBones) for (int k=0;k<3;k++) direction[k]=world[toe*12+9+k]-ankle[k];
        solveLimb(rig,world,foot.bone,goal);
        if (toe<rig.numBones) {
            for (int k=0;k<3;k++) direction[k]+=ankle[k];
            pointJoint(rig,world,foot.bone,toe,direction);
        }
        rotateJoint(rig,world,foot.bone,up,foot.normal);
    }
}

// DS weaponmodel::drawParachute arch with inflated cells and two
// suspension fans. Use triangles so the same mesh works on PICA200.
void pc_chute::draw(float x,float y,float z,float heading,unsigned id,float phase) {
    if (!canopy(id)) return;
    const float open=id==971 ? fminf(1.f,.08f+phase*1.45f) : 1.f;
    const float bank=id==976 ? 1.f : id==978 ? -1.f : 0.f;
    glPushAttrib(GL_ENABLE_BIT|GL_CURRENT_BIT);
    glDisable(GL_TEXTURE_2D);
    glDisable(GL_CULL_FACE);
    glPushMatrix();
    glTranslatef(x,z+1.35f,-y);
    glRotatef(heading*57.29578f,0,1,0);
    glRotatef(bank*12,0,0,1);
    glBegin(GL_TRIANGLES);
    auto vertex=[&](float u,float v,float seam=0.f) {
        glVertex3f(2.85f*u*open,(3.45f-1.12f*u*u-.18f*v*v+seam)*open,1.1f*v*open);
    };
    for (int i=0;i<10;i++) {
        const float a=(i-5)*.2f,b=a+.2f;
        for (int j=0;j<4;j++) {
            float v=(j-2)*.5f,w=v+.5f;
            bool red=i<2 || i>=8 || i==4 || i==5;
            glColor4ub(red ? 202 : 235,red ? 45 : 222,red ? 32 : 192,255);
            vertex(a,v); vertex(b,v); vertex(b,w);
            vertex(a,v); vertex(b,w); vertex(a,w);
            glColor4ub(red ? 115 : 154,red ? 20 : 146,red ? 18 : 126,255);
            vertex(a,v,-.16f); vertex(b,v,-.16f); vertex(b,w,-.16f);
            vertex(a,v,-.16f); vertex(b,w,-.16f); vertex(a,w,-.16f);
        }
        for (int side=-1;side<=1;side+=2) {
            glColor4ub(92,49,37,255);
            vertex(a,side); vertex(b,side); vertex(a,side,-.16f);
            vertex(b,side); vertex(b,side,-.16f); vertex(a,side,-.16f);
            if (i==1 || i==3 || i==6 || i==8) continue;
            glColor4ub(42,40,42,255);
            const float grip=a<0 ? -.24f : .24f;
            float u=a<0 ? a : b;
            vertex(u-.008f,side,-.16f); vertex(u+.008f,side,-.16f);
            glVertex3f(grip,0,0);
        }
    }
    glEnd();
    glPopMatrix();
    glPopAttrib();
}

#include "prologue.inc"

extern "C" void pc_actor_draw(const unsigned char light[3]) {
    if (drawPrologue(light)) return;
    if (mp_spectating()) return;
    if (!mp_playing() && mp_game::drawScriptPose(1,light)) return;
    // Door clips are relative to the vehicle. Bind the same root motion
    // to the selected network skin without applying its world pose twice.
    if (mp_playing() && current>=PC_SEATED && current<=PC_CLOSE_R) {
        if (mp_game::localSkin()) {
            int slot=pc_ped::networkSkin(mp_game::localSkin(),0);
            anim::Player door{};
            if (slot>=0 && pc_ped::bindAnimation(slot,door,playback.clip)) {
                door.extractRoot=false;
                door.loop=playback.loop;
                anim::setTime(door,playback.time);
                pc_ped::State seated{};
                seated.motion=pc_ped::Seated;
                if (current==PC_SEATED && pc_weapons::driving()) {
                    seated.weapons.selected=player::g.weaponType;
                    seated.aiming=pc_weapons::aiming();
                    seated.aimBlend=pc_weapons::aimBlend();
                    const auto aim=pc_weapons::localDriveAim();
                    seated.aimPitch=aim.pitch;
                    seated.seatYaw=aim.yaw;
                    seated.shotAge=pc_weapons::shotAge();
                    seated.reloadAge=pc_weapons::driveReloadAge();
                    seated.driveRight=(mp_game::seat()&1)!=0;
                }
                pc_ped::render(slot,seated,door,light);
                return;
            }
        }
    } else {
        const auto& local=player::g;
        pc_chute::draw(local.x,local.y,local.z,local.heading,pc_chute::animation(current),pc_actor_phase());
        if (mp_draw_local(light)) return;
    }
    if (alternateSlot>=0 && !mp_playing() && !pc_weapons::armed()) {
        const auto& p=player::g;
        pc_ped::State s{pc_scm::rules().playerModel,p.x,p.y,p.z,p.heading,p.speed,alternateMotion};
        pc_ped::render(alternateSlot,s,alternatePose,light);
        return;
    }
	if (pc_weapon_zoom()>1.f) return;
	if (current<0) return;
	anim::Local locals[N],prior[N];
	const anim::Local* poses[]={locals,prior};
	const s32 oldWeight=blendDuration>0 ? lroundf(4096.f*blendTime/blendDuration) : 0;
	const s32 weights[]={4096-oldWeight,oldWeight};
	s32 world[N*12];
	sampleBody(&skeleton,playback,locals);
    if (current>=PC_GUN_BACK && current<=PC_GUN_RIGHT) {
        diagonal(skeleton,playback,locals,pc_weapons::travelOffset());
    }
	if (oldWeight) sampleBody(&skeleton,previous,prior);
	const bool climbing=player::isClimbing();
	const bool gun=!climbing && !player::isDown() && ((mp_playing() && ((current>=PC_PUNCH1 && current<=PC_PUNCH3) || (current>=PC_KNIFE_IDLE && current<=PC_STEALTH))) || current<PC_TREAD || current==PC_FIGHT || (current==PC_JETPACK && pc_jetpack::canShoot(player::g.weaponType)) || (current==PC_SEATED && pc_weapons::driving()));
	anim::Local* layers[]={locals,prior};
	if (gun) pc_weapons::pose(skeleton,layers,oldWeight ? 2 : 1);
	anim::blendWorld(&skeleton,poses,weights,oldWeight ? 2 : 1,world);
	if (climbing) plantHands(skeleton,world,lift+swimLift);
    else plantFeet(skeleton,world,lift+swimLift);
    if (gun && pc_weapons::aimBlend()>0) {
        const int weapon=player::g.weaponType;
        const float weight=pc_weapons::aimBlend()*(1-pc_weapons::reloadWeight(weapon,-1,true));
        const float kick=pc_weapons::recoil(weapon,pc_weapons::shotAge(),player::isCrouching());
        const unsigned seat=mp_playing() ? mp_game::seat() : pc_car::current().doorSeat;
        const auto aim=current==PC_SEATED ? pc_weapons::localDriveAim() :
            pc_weapons::DriveAim{0,pc_weapons::shotPitch()};
        if (current==PC_SEATED && pc_weapons::driveClipReady(aim.yaw,seat&1))
            aimSeat(skeleton,world,aim.pitch-3.f*kick,aim.yaw,weight);
        else aimArms(skeleton,world,weapon,aim.pitch,kick,
                current!=PC_SEATED && pc_weapons::twin(weapon),weight,aim.yaw);
    }
    if (!mp_playing()) playerGaze(skeleton,world);
    anim::shoulderBoneRotation(world,shoulders);
    bulletReaction(nullptr,skeleton,world);
    if (mp_playing()) mp_game::captureBones(nullptr,skeleton,world,lift+swimLift);
	const auto& p=player::g;
	if (current<PC_TREAD || current>=PC_FIGHT) drawShadow(p);
	glPushMatrix();
	if (current<PC_SEATED || current>=PC_FIGHT) {
		glTranslatef(p.x,p.z+lift+swimLift,-p.y);
		glRotatef(p.heading*57.29578f,0,1,0);
		glRotatef(-90,1,0,0);
	}
	glColor3ubv(light);
	glEnable(GL_TEXTURE_2D);
	for (int i=0;i<5;++i) drawPart(parts[i],textures[i==2 ? 0 : i],skeleton,world);
	if (current==PC_JETPACK) pc_weapons::drawProp(2,skeleton,world);
	if (gun && (current!=PC_THROW || playback.time<12)) pc_weapons::hand(skeleton,world);
	glPopMatrix();
}

extern "C" void pc_actor_close() {
    pc_scm::closeCast();
    alternateSlot=-1;
	if (archive) fclose(archive);
	img_free(entries);
	archive=nullptr; entries=nullptr;
    for (auto& group:rides) for (auto& clip:group.clip) {
        if (clip) animstore::release(clip);
        clip=nullptr;
    }
	for (auto& c:clips) { if (c) animstore::release(c); c=nullptr; }
    if (rightLaunch) animstore::release(rightLaunch);
    rightLaunch=nullptr;
    for (auto& c:stops) { if (c) animstore::release(c); c=nullptr; }
    for (auto& p:parts) releasePart(p);
    nextSlot=4;
	glDeleteTextures(5,textures);
	memset(textures,0,sizeof textures);
	mem::free(skeleton.bindQ);
	skeleton={}; current=-1; job=0; lift=swimLift=0;
}

#include "custom_models.inc"

namespace pc_ped {
namespace {
struct Civilian {
    SkinLod lod;
	Part part;
	anim::Skeleton rig;
	anim::Node* bones;
	GLuint materials[16];
	float height;
	animstore::Clip* motions[BladeIdle];
	anim::Player driver;
#ifdef __3DS__
    // Part::vertices belongs to the model, so another actor using the
    // same skin always invalidates the last deformed pose.
    const anim::Player* owner;
    Motion lastMotion;
    unsigned lastFrame;
#endif
	anim::Local* standing;
} civilians[PlayerSkin];
}

bool loadModel(original_world& world,int slot,const pedparse_ide_entry& def) {
	auto& m=civilians[slot];
	auto& p=m.part;
	ide_object object{};
	memcpy(object.name,def.model,sizeof object.name);
	auto& source=def.id>=300 && def.id<=311 ? pc_weapons::multiplayerAssets() : world;
    CustomAsset asset;
    bool custom=def.id>=20001;
    if (custom ? !asset.load(def.id,p.model) :
        !original_world_load_mesh(&source,&object,&p.model) || !p.model.geometry_count) return false;
	p.mesh=p.model.geometries;
	if (!preparePart(p)) return false;
    // A streamed skin owns one tightly sized block for its hierarchy,
    // local binds, translations and idle pose. Unused slots own none.
    const unsigned n=p.mesh->skin->num_bones;
    static_assert(sizeof(anim::Node)%alignof(s32)==0 && alignof(anim::Local)==alignof(s32));
    m.bones=static_cast<anim::Node*>(mem::alloc(n*(sizeof(anim::Node)+15*sizeof(s32)+sizeof(anim::Local)),mem::TAG_MODEL));
    if (!m.bones) return false;
    auto* local=reinterpret_cast<s32*>(m.bones+n);
    auto* positions=local+12*n;
    memset(positions,0,3*n*sizeof(s32));
    m.standing=reinterpret_cast<anim::Local*>(positions+3*n);
    if (!makeSkeleton(p,m.rig,m.bones,local,positions)) return false;
    // The sampler and attachment paths now use the runtime skeleton.
    free(p.model.frames); p.model.frames=nullptr; p.model.frame_count=0;
    free(p.model.hanim); p.model.hanim=nullptr; p.model.hanim_count=0;
    free(p.model.atomics); p.model.atomics=nullptr; p.model.atomic_count=0;
    auto& mesh=p.model.geometries[0];
    free(mesh.skin->inv_matrices); mesh.skin->inv_matrices=nullptr;
    free(mesh.normals); mesh.normals=nullptr;
    free(mesh.colors); mesh.colors=nullptr;
	const auto& g=*p.mesh;

	if (g.material_count>16) return false;
	bool textured=false;
	for (unsigned i=0;i<g.material_count;i++) {
		const auto* name=g.materials[i].texture;
		Image image;
		auto& txd=def.id>=300 && def.id<=302 ? world : source;
        if (!*name) continue;
        // Restrict reuse to this skin's dictionary, including 0.3.DL skins.
        for (unsigned j=0;j<i;j++) {
            if (m.materials[j] && !strcmp(name,g.materials[j].texture)) {
                m.materials[i]=m.materials[j];
                break;
            }
        }
        if (m.materials[i]) continue;
        if (custom) {
            if (!asset.image(name,image)) return false;
        } else if (!original_world_load_texture(&txd,def.txd,name,&image.data,&image.w,&image.h)) continue;
		glGenTextures(1,&m.materials[i]);
        if (!m.materials[i]) return false;
		glBindTexture(GL_TEXTURE_2D,m.materials[i]);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
		glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
		glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,image.w,image.h,0,GL_RGBA,GL_UNSIGNED_BYTE,image.data);
		textured=true;
	}
	if (!textured) return false;
	bool female=!strcasecmp(def.type,"CIVFEMALE");
	const char* names[]={female ? "WOMAN_walknorm" : "WALK_civi","IDLE_chat",
	                     female ? "woman_run" : "run_civi","IDLE_stance","CAR_jackedLHS","getup","CAR_sit",
	                     "HIT_front","FightA_1","KO_skid_back","WEAPON_crouch","CAR_getin_LHS","CAR_getin_RHS",
                         "CAR_getout_LHS","CAR_getout_RHS","CAR_shuffle_RHS",
                         "KO_skid_front","KO_skid_back","FLOOR_hit","FLOOR_hit_f","getup","getup_front"};
	static_assert(sizeof names/sizeof *names==BladeIdle);
	for (int i=0;i<BladeIdle;i++) m.motions[i]=animstore::acquire(block,names[i]);
	if (!m.motions[Walk] || !m.motions[Idle] || glGetError()!=GL_NO_ERROR) return false;
	// Civilian bind poses need not be upright. Measure the actual idle feet.
	anim::Player idle{};
	animate(slot,Idle,idle,true);
	anim::Local locals[N];
	const anim::Local* poses[]={locals};
	const s32 weights[]={4096};
	s32 pose[N*12];
	anim::sampleLocal(&m.rig,idle,locals);
	memcpy(m.standing,locals,m.rig.numBones*sizeof(*locals));
	anim::blendWorld(&m.rig,poses,weights,1,pose);
	skinPart(p,m.rig,pose);
	for (unsigned i=0;i<g.vertex_count;i++) m.height=fmaxf(m.height,-p.vertices[3*i+2]);
    if (slot>=Models) m.lod.build(g);
	return true;
}

void releaseModel(int slot) {
    auto& m=civilians[slot];
    {
		for (auto* clip:m.motions) if (clip) animstore::release(clip);
		for (unsigned i=0;i<16;i++) {
            if (!m.materials[i]) continue;
            for (unsigned j=i+1;j<16;j++)
                if (m.materials[j]==m.materials[i]) m.materials[j]=0;
        }
        glDeleteTextures(16,m.materials);
        mem::free(m.bones);
        mem::free(m.part.inverse);
#ifdef __3DS__
        m.part.indexed.release();
#endif
        m.lod.release();
        mem::free(m.part.vertices);
		dff_free_model(&m.part.model);
		mem::free(m.rig.bindQ);
		m={};
	}
}

void releaseModels() {
    clearSkins();
    for (int i=0;i<Models;i++) releaseModel(i);
}
bool bindAnimation(int slot,anim::Player& pose,anim::Clip clip) {
    if (slot<0 || !clip) return false;
    if (slot==PlayerSkin) return anim::play(pose,&skeleton,clip);
#ifdef __3DS__
    civilians[slot].owner=nullptr;
#endif
    return anim::play(pose,&civilians[slot].rig,clip);
}
void animate(int slot,Motion motion,anim::Player& playback,bool restart) {
    if (slot==PlayerSkin) {
        if (restart) {
            int index=motion==Walk ? PC_WALK : motion==Run ? PC_RUN : motion==Seated ? PC_SEATED :
                motion==Hurt ? PC_HURT : motion==Down ? PC_DOWN : motion==Counter ? PC_PUNCH1 :
                motion==EnterLeft ? PC_ENTER_L : motion==EnterRight ? PC_ENTER_R :
                motion==ExitLeft ? PC_EXIT_L : motion==ExitRight ? PC_EXIT_R : motion==Shuffle ? PC_SHUFFLE :
                motion>=BladeIdle ? PC_KNIFE_IDLE+int(motion)-int(BladeIdle) : PC_IDLE;
            bindAnimation(slot,playback,animstore::entry(clips[index] ? clips[index] : clips[PC_IDLE]));
            playback.extractRoot=true;
            playback.loop=motion==Jetpack || (motion!=Hurt && motion!=Down && motion!=Counter && motion<=BladeIdle);
        }
        anim::advance(playback,1);
        return;
    }
	auto& m=civilians[slot];
	if (restart) {
#ifdef __3DS__
        if (m.owner==&playback) m.owner=nullptr;
#endif
		auto* clip=motion>=BladeIdle ? clips[PC_KNIFE_IDLE+int(motion)-int(BladeIdle)] : m.motions[motion];
		if (!clip) clip=m.motions[motion==Run ? Walk : Idle];
		anim::play(playback,&m.rig,animstore::entry(clip));
		playback.extractRoot=motion!=Pulled;
		playback.loop=motion==Jetpack || motion==BladeIdle || (motion!=Pulled && motion!=Rise && motion<Hurt);
	}
	anim::advance(playback,1);
}

static void overlayLegs(const anim::Skeleton& rig,anim::Player& legs,anim::Local* current) {
    // HAnim pelvis, left leg and right leg. The upper-body action
    // keeps its own clock while the feet follow the movement cycle.
    anim::Local gait[N];
    sampleBody(&rig,legs,gait);
    for (int i=0;i<rig.numBones;i++) {
        int bone=rig.nodes[i].boneId;
        if (bone==0 || bone==1 || (bone>=41 && bone<=44) || (bone>=51 && bone<=54))
            current[i]=gait[i];
    }
}
void snapshot(int slot,anim::Player& pose,anim::Local* out,anim::Player* legs) {
    auto& rig=slot==PlayerSkin ? skeleton : civilians[slot].rig;
    sampleBody(&rig,pose,out);
    if (pose.rootNode<0 || !pose.nodeSeq[pose.rootNode]) {
        // Upper-body-only actions retain the standing legs and spine.
        anim::Local base[N];
        const anim::Local* idle=nullptr;
        if (slot==PlayerSkin) {
            anim::Player standing{};
            if (!anim::play(standing,&rig,animstore::entry(clips[PC_IDLE]))) return;
            standing.extractRoot=true;
            anim::sampleLocal(&rig,standing,base);
            idle=base;
        } else idle=civilians[slot].standing;
        for (int i=0;i<rig.numBones;i++) if (!pose.nodeSeq[i]) out[i]=idle[i];
    }
    if (legs) overlayLegs(rig,*legs,out);
}
// Interrupt a running blend at its last rendered pose. The prior buffer
// belongs to the avatar and may also be the destination.
void snapshotTransition(int slot,anim::Player& pose,const State& state,anim::Local* out) {
    const int w=state.priorWeight;
    if (!state.prior || w<=0) return snapshot(slot,pose,out,state.lowerBody);
    const auto& rig=slot==PlayerSkin ? skeleton : civilians[slot].rig;
    if (w>=4096) {
        if (out!=state.prior) memcpy(out,state.prior,rig.numBones*sizeof *out);
        return;
    }
    anim::Local current[N];
    snapshot(slot,pose,current,state.lowerBody);
    for (int i=0;i<rig.numBones;i++) {
        const auto& a=current[i];
        const auto& b=state.prior[i];
        // Same quaternion hemisphere as anim::blendWorld. Normalize before
        // reusing this pose as a layer in the next blend.
        int64_t dot=0;
        for (int j=0;j<4;j++) dot+=int64_t(a.q[j])*b.q[j];
        const int weight=dot<0 ? -w : w;
        float length2=0;
        for (int j=0;j<4;j++) {
            const int q=((a.q[j]*(4096-w))>>12)+((b.q[j]*weight)>>12);
            out[i].q[j]=q;
            length2+=float(q)*q;
        }
        if (length2>0) {
            const float scale=4096.f/sqrtf(length2);
            for (auto& q:out[i].q) q=lroundf(q*scale);
        }
        for (int j=0;j<3;j++)
            out[i].t[j]=(int64_t(a.t[j])*(4096-w)+int64_t(b.t[j])*w)>>12;
    }
}
// Rotate each joint and its descendants together, preserving limb lengths.
// Alternating elbow and shoulder corrections pull the wrists behind the back.
static void cuffPose(const anim::Skeleton& rig,s32* world,float weight) {
    auto find=[&](int tag) {
        for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==tag) return i;
        return -1;
    };
    int pelvis=find(1);
    if (pelvis<0) return;
    for (int side=0;side<2;side++) {
        int hand=find(side ? 34 : 24);
        if (hand<0) continue;
        auto* wrist=world+12*hand+9;
        auto* hip=world+12*pelvis+9;
        float target[]={hip[0]+(side ? -300.f : 300.f),hip[1]-940.f,hip[2]+210.f};
        for (int k=0;k<3;k++) target[k]=wrist[k]+weight*(target[k]-wrist[k]);
        reachWrist(rig,world,hand,target,8);
    }
}
static void composePose(const State& s,const anim::Skeleton& rig,anim::Local* current,s32* world,bool localPlayer=false) {
    if (s.lowerBody) overlayLegs(rig,*s.lowerBody,current);
    const anim::Local* layers[]={current,s.prior};
    const s32 weights[]={4096-s.priorWeight,s.priorWeight};
    anim::blendWorld(&rig,layers,weights,s.priorWeight ? 2 : 1,world);
    if (s.aimBlend>0) {
        const int weapon=s.weapons.selected;
        const float weight=s.aimBlend*(1-pc_weapons::reloadWeight(weapon,s.reloadAge,localPlayer));
        const float kick=pc_weapons::recoil(weapon,s.shotAge,s.duck);
        if (s.motion==Seated && pc_weapons::driveClipReady(s.seatYaw,s.driveRight))
            aimSeat(rig,world,s.aimPitch-3.f*kick,s.seatYaw,weight);
        else if (mp_playing() || (!localPlayer && s.motion!=Seated))
            aimArms(rig,world,weapon,s.aimPitch,kick,s.motion!=Seated && pc_weapons::twin(weapon,&s),weight,s.seatYaw);
    }
    if (localPlayer && !mp_playing()) playerGaze(rig,world);
    else scriptGaze(rig,world,s.look.yaw,s.look.pitch);
    if (s.special==24) cuffPose(rig,world,weights[0]/4096.f);
}
// Sample independently of visibility. Off-screen actors may never have
// rendered, and the 3DS renderer can skip poses at long distances.
bool sampleBone(int slot,anim::Player& pose,const State* state,int node,scm::ObjectPose& out) {
    // ePedNode -> HAnim bone tag. Some scripts already pass a hand tag.
    static constexpr int tags[]={0,3,5,32,22,34,24,41,51,43,53,52,42,33,23,31,21,4,8};
    if (slot<0 || slot>PlayerSkin || !pose.clip.data) return false;
    const int tag=unsigned(node)<sizeof tags/sizeof *tags ? tags[node] : node;
    auto& rig=slot==PlayerSkin ? skeleton : civilians[slot].rig;
    for (int i=0;i<rig.numBones;i++) if (rig.nodes[i].boneId==tag) {
        anim::Local locals[N];
        s32 world[N*12];
        snapshot(slot,pose,locals);
        if (state) composePose(*state,rig,locals,world);
        else {
            const anim::Local* layer=locals;
            const s32 weight=4096;
            anim::blendWorld(&rig,&layer,&weight,1,world);
        }
        const auto* m=world+i*12;
        for (int k=0;k<3;k++) {
            out.pos[k]=m[9+k]/4096.f;
            for (int j=0;j<3;j++) out.basis[k][j]=m[k*3+j]/4096.f;
        }
        out.pos[2]+=slot==PlayerSkin ? lift : civilians[slot].height;
        out.updateHeading();
        return true;
    }
    return false;
}
bool playerBone(int node,scm::ObjectPose& out) {
    return sampleBone(PlayerSkin,playback,nullptr,node,out);
}
bool sampleHitPose(int slot,const State& state,anim::Player& playback,mp::HitPose& body) {
    if (slot<0 || slot>=PlayerSkin || !playback.clip.data) return false;
    auto& m=civilians[slot];
    anim::Local locals[N];
    s32 world[N*12];
    if (state.motion==Chat) {
        memcpy(locals,m.standing,m.rig.numBones*sizeof(*locals));
        anim::Local* base=locals;
        anim::overlayRotations(&m.rig,playback,&base,1);
    } else sampleBody(&m.rig,playback,locals);
    if (state.aiming) pc_weapons::npcPose(state,m.rig,locals);
    composePose(state,m.rig,locals,world);
    body.mask=0;
    for (int i=0;i<m.rig.numBones;i++) {
        const auto* v=world+i*12+9;
        body.set(m.rig.nodes[i].boneId,v[0]/4096.f,v[1]/4096.f,
                 v[2]/4096.f+(state.motion==Seated ? 0.f : m.height));
    }
    if (body.mask!=0x1ffff) return false;
    // The upper torso capsule has a 15 cm end cap. Stop its axis below
    // the neck so the cap cannot swallow the head on shorter skeletons.
    for (int i=0;i<3;i++)
        body.joint[3][i]+=.35f*(body.joint[2][i]-body.joint[3][i]);
    return true;
}
// Rotate around the synced ped centre before capturing hit zones and props.
// Heading is applied separately by the actor transform.
static void tiltFootPose(const State& state,const anim::Skeleton& rig,s32* world,float height) {
    if ((!state.footPitch && !state.footRoll) || state.motion==Seated) return;
    const mp::HitFrame tilt({0,0,0,0,0,state.footPitch,state.footRoll});
    const float offset=(height-.9f)*4096;
    for (int i=0;i<rig.numBones*12;i+=3) {
        const float shift=i%12==9 ? offset : 0.f;
        float v[]={float(world[i]),float(world[i+1]),world[i+2]+shift};
        tilt.world(v);
        world[i]=lroundf(v[0]);
        world[i+1]=lroundf(v[1]);
        world[i+2]=lroundf(v[2]-shift);
    }
}
void render(int slot,const State& state,anim::Player& playback,const unsigned char light[3]) {
    const bool localPlayer=&playback==&alternatePose || (mp_playing() && mp_game::localClimber(state));
    const bool climbing=localPlayer && player::isClimbing();
    const bool busy=climbing || (localPlayer && player::isDown());
    bool distant=false;
    if (!localPlayer && mp_playing() && state.motion!=Seated) {
#ifdef __3DS__
        const float d2=ctr::frustum.distanceSquared(state.x,state.y,state.z+.85f,2.5f);
        const float range=28;
#else
        const auto& camera=pc_visibility::camera;
        const float d2=camera.distanceSquared(state.x,state.y,state.z+.85f,2.5f);
        const float range=camera.lod;
#endif
        distant=d2>range*range;
        if (distant) ++pc_visibility::crowd.distant;
        else ++pc_visibility::crowd.detailed;
    }
    if (slot==PlayerSkin) {
        anim::Local local[N];
        snapshot(slot,playback,local);
        diagonal(skeleton,playback,local,state.gunTravel);
        if (!busy && (state.aiming || state.aimBlend>0)) {
            anim::Local* layer=local;
            if (localPlayer) pc_weapons::pose(skeleton,&layer,1);
            else pc_weapons::npcPose(state,skeleton,local);
        }
        s32 world[N*12];
        composePose(state,skeleton,local,world,localPlayer);
        if (climbing) plantHands(skeleton,world,lift);
        else if (localPlayer) plantFeet(skeleton,world,lift);
        anim::shoulderBoneRotation(world,shoulders);
        bulletReaction(&state,skeleton,world);
        tiltFootPose(state,skeleton,world,lift);
        mp_game::captureBones(&state,skeleton,world,lift);
        glPushMatrix();
        if (state.motion!=Seated) {
            if (!distant) drawShadow(state);
            glTranslatef(state.x,state.z+lift,-state.y);
            glRotatef(state.heading*57.29578f,0,1,0);
            glRotatef(-90,1,0,0);
        }
        glColor3ubv(light);
        glEnable(GL_TEXTURE_2D);
        for (int i=0;i<5;i++) drawPart(parts[i],textures[i==2 ? 0 : i],skeleton,world);
        if (state.special) pc_weapons::drawProp(state.special,skeleton,world);
        if (!busy && state.weapons.selected && (!state.special || (state.special==2 && pc_jetpack::canShoot(state.weapons.selected)))) pc_weapons::npcHand(state,skeleton,world);
        glPopMatrix();
        return;
    }
    auto& m=civilians[slot];
    bool update=true, shadow=state.motion!=Seated && state.motion!=Pulled;
#ifdef __3DS__
    // The vehicle owns the transform and visibility of seated occupants.
    const float d2=state.motion==Seated ? 0.f :
        ctr::frustum.distanceSquared(state.x,state.y,state.z+.85f,2.f);
    if (d2<0) return;
    shadow=shadow && d2<28*28;
    const unsigned interval=d2>45*45 ? 3 : d2>22*22 ? 2 : 1;
    if (m.owner==&playback && state.motion==m.lastMotion &&
        ctr::frustum.frame-m.lastFrame<interval) {
        update=false;
    } else {
        m.owner=&playback;
        m.lastMotion=state.motion;
        m.lastFrame=ctr::frustum.frame;
    }
#endif
    const bool gun=!busy && mp_playing() && state.health>0 && (pc_weapons::magazine(state.weapons.selected) || state.weapons.selected==4 || state.weapons.selected==16);
    const bool aim=!busy && (state.aiming || state.aimBlend>0) && (gun || state.motion==Idle || state.motion==Crouch || state.motion==Seated) && state.health>0;
    s32 world[N*12];
    if (climbing || aim || gun || state.special || state.priorWeight) update=true;
    if (update) {
        anim::Local locals[N];
        if (state.motion==Chat && m.motions[Chat]) {
            // IDLE_chat only animates the upper body. Keep the idle root and legs.
            memcpy(locals,m.standing,m.rig.numBones*sizeof(*locals));
            anim::Local* base=locals;
            anim::overlayRotations(&m.rig,playback,&base,1);
        } else if (mp_playing()) snapshot(slot,playback,locals);
        else sampleBody(&m.rig,playback,locals);
        diagonal(m.rig,playback,locals,state.gunTravel);
        if (aim) {
            anim::Local* layer=locals;
            if (localPlayer) pc_weapons::pose(m.rig,&layer,1);
            else pc_weapons::npcPose(state,m.rig,locals);
        }
        composePose(state,m.rig,locals,world,localPlayer);
        if (climbing) plantHands(m.rig,world,m.height);
        else if (localPlayer) plantFeet(m.rig,world,m.height);
        bulletReaction(&state,m.rig,world);
        tiltFootPose(state,m.rig,world,m.height);
        if (mp_playing()) mp_game::captureBones(&state,m.rig,world,m.height);
    }
    if (shadow && !distant) drawShadow(state);
	glPushMatrix();
	if (state.motion!=Seated) {
		glTranslatef(state.x,state.z+m.height,-state.y);
		glRotatef(state.heading*57.29578f,0,1,0);
		glRotatef(-90,1,0,0);
	}
	glColor3ubv(light);
	glEnable(GL_TEXTURE_2D);
	const auto* lod=distant && m.lod.count ? &m.lod : nullptr;
    if (lod) pc_visibility::crowd.saved+=m.part.mesh->triangle_count-lod->count;
    drawPart(m.part,m.materials[0],m.rig,update ? world : nullptr,m.materials,lod);
    if (state.special) pc_weapons::drawProp(state.special,m.rig,world);
    if ((!state.special || (state.special==2 && pc_jetpack::canShoot(state.weapons.selected))) && (aim || gun) && (state.motion!=Throw || playback.time<12)) pc_weapons::npcHand(state,m.rig,world);
	glPopMatrix();
}

void seated(int slot,const unsigned char light[3]) {
	auto& m=civilians[slot];
	if (!m.driver.duration) animate(slot,Seated,m.driver,true);
	State state{};
	state.motion=Seated;
	render(slot,state,m.driver,light);
}
}
