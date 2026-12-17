extern "C" {
#include "platform/pc/gameplay.h"
#include "tools/portable/txd.h"
}
#include "game/anim.h"
#include "game/shoulders.h"
#include "platform/pc/pedestrians.h"
#include "game/animstore.h"
#include "game/collision.h"
#include "game/player.h"
#include "mem/mem.h"
#include "src/platform/files.h"
#include <GL/gl.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {
constexpr int N=anim::MAX_NODES;
struct Part {
	dff_model model;
	const dff_geometry* mesh;
	s32 inverse[N*12];
	float* vertices;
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
static GLuint textures[5];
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
static float blendTime,swimLift;
constexpr float Transition=.14f;
static animstore::Clip* clips[PC_MOTION_COUNT];
static int swimBlock=-1;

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
			if (!strcasecmp(t.name,name)) return txd_decode(&t,0,&data,&w,&h) && w && h;
		return false;
	}
};

bool loadTexture(int part) {
	if (!outfit[part].dictionary) return true;
	Image base;
	if (!base.load(outfit[part].dictionary,outfit[part].texture)) return false;
	if (part==0) {
		// CClothesBuilder::ConstructTextures. The hands also use this composite.
		Image shirt;
		if (!shirt.load("vest.txd","vest")) return false;
		for (unsigned y=0;y<base.h;++y) for (unsigned x=0;x<base.w;++x) {
			auto* dst=base.data+4ull*(y*base.w+x);
			const auto* src=shirt.data+4ull*((y*shirt.h/base.h)*shirt.w+x*shirt.w/base.w);
			for (int k=0;k<3;++k) dst[k]=(src[k]*src[3]+dst[k]*(255-src[3])+127)/255;
		}
	}
	glGenTextures(1,&textures[part]);
	glBindTexture(GL_TEXTURE_2D,textures[part]);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D,0,GL_RGBA,base.w,base.h,0,GL_RGBA,GL_UNSIGNED_BYTE,base.data);
	return glGetError()==GL_NO_ERROR;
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
	for (unsigned j=0;j<g.skin->num_bones*12;++j)
		p.inverse[j]=lround(g.skin->inv_matrices[j/3*4+j%3]*4096);
	p.vertices=(float*)mem::alloc(sizeof(float)*3*g.vertex_count,mem::TAG_MODEL);
	return p.vertices!=nullptr;
}

bool loadPart(int i) {
	Part& p=parts[i];
	mem::Scratch scratch;
	size_t size;
	const auto* bytes=readEntry(scratch,outfit[i].mesh,size);
	if (!bytes || !dff_parse_model(bytes,size,&p.model) || !p.model.geometry_count) return false;
	p.mesh=p.model.geometries;
	if (!preparePart(p)) return false;
	const auto& g=*p.mesh;
	if (!i) {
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
	for (unsigned j=0;j<g.vertex_count;++j) lift=fmaxf(lift,-g.vertices[3*j+2]);
	return loadTexture(i);
}

// Project a soft contact shadow onto the local floor plane. A ray that
// misses the floor or hits a steep wall must not paint a floating disc.
template<class Actor> void drawShadow(const Actor& p) {
	col::Hit hit;
	if (!col::groundAt(p.x,p.y,p.z+.12f,p.z-3.f,hit) || hit.nz<.65f) return;
	const float height=fmaxf(0,p.z-hit.z);
	const float radius=.51f+height*.08f;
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

void skinPart(const Part& part,const anim::Skeleton& skeleton,const s32* world) {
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
			const float w=skin.weights[4*i+k]/4096.f;
			if (!w || bone>=skel.numBones) continue;
			const s32* m=matrices+bone*12;
			for (int j=0;j<3;++j) dst[j]+=w*(v[0]*m[j]+v[1]*m[j+3]+v[2]*m[j+6]+m[j+9]);
		}
	}
}

void drawPart(const Part& part,GLuint texture,const anim::Skeleton& skeleton,const s32* world,
              const GLuint* materials=nullptr) {
	skinPart(part,skeleton,world);
	const auto& g=*part.mesh;
	glBindTexture(GL_TEXTURE_2D,texture);
	glBegin(GL_TRIANGLES);
	for (unsigned i=0;i<g.triangle_count;++i) {
		const auto* tri=g.triangles+4*i;
		if (tri[0]>=g.vertex_count || tri[1]>=g.vertex_count || tri[2]>=g.vertex_count) continue;
		if (materials && tri[3]<g.material_count && materials[tri[3]] && texture!=materials[tri[3]]) {
			glEnd();
			texture=materials[tri[3]];
			glBindTexture(GL_TEXTURE_2D,texture);
			glBegin(GL_TRIANGLES);
		}
		for (int j=0;j<3;++j) {
			const auto* uv=g.uvs+2*tri[j];
			glTexCoord2d(uv[0],uv[1]);
			glVertex3fv(part.vertices+3*tri[j]);
		}
	}
	glEnd();
}
}

extern "C" int pc_actor_step() {
	if (!job && !openArchive()) return -1;
	if (job<5) {
		if (!loadPart(job)) { fprintf(stderr,"Player part unavailable: %s\n",outfit[job].mesh); return -1; }
		++job;
		return 0;
	}
	if (job==5) {
		fclose(archive); archive=nullptr;
		img_free(entries); entries=nullptr;
		if (block<0) block=animstore::openFile("game:/anim/ped.ifp");
		if (block<0) return -1;
		const char* names[]={"IDLE_stance","WALK_player","run_player","sprint_civi","jump_glide"};
		for (int i=0;i<5;++i) {
			clips[i]=animstore::acquire(block,names[i]);
			if (!clips[i]) { fprintf(stderr,"Missing clip %s\n",names[i]); return -1; }
		}
		++job;
		return 0;
	}
	if (job==6) {
		if (swimBlock<0) swimBlock=animstore::openArchive("swim.ifp");
		const char* names[]={"Swim_Tread","Swim_Breast","SWIM_crawl"};
		for (int i=PC_TREAD;i<PC_SEATED;i++) {
			if (swimBlock>=0) clips[i]=animstore::acquire(swimBlock,names[i-PC_TREAD]);
		}
		if (!clips[PC_TREAD]) clips[PC_TREAD]=animstore::acquire(block,"Swim_Tread");
		clips[PC_SEATED]=animstore::acquire(block,"CAR_sit");
		++job;
		return 0;
	}
	static const char* const names[]={
		"CAR_open_LHS","CAR_open_RHS","CAR_pullout_LHS","CAR_getin_LHS","CAR_getin_RHS",
		"CAR_closedoor_LHS","CAR_closedoor_RHS","CAR_shuffle_RHS","CAR_getout_LHS",
		"CAR_getout_RHS","CAR_close_LHS","CAR_close_RHS",
		"FIGHTIDLE","FightA_1","FightA_2","FightA_3","HIT_front","KO_skid_back"
	};
	static_assert(sizeof names/sizeof *names==PC_MOTION_COUNT-PC_OPEN_L);
	if (job<7+PC_MOTION_COUNT-PC_OPEN_L) {
		int i=job++-7;
		clips[PC_OPEN_L+i]=animstore::acquire(block,names[i]);
		return 0;
	}
	if (current<0) {
		pc_actor_tick(PC_IDLE,0);
		fprintf(stderr,"Player: %u bones, 5 parts, lift %.2f\n",skeleton.numBones,lift);
	}
	return current>=0 ? 1 : -1;
}

extern "C" float pc_actor_phase() {
	return playback.duration ? float(playback.time)/playback.duration : 0;
}

extern "C" void pc_actor_tick(int movement,float seconds) {
	if (unsigned(movement)>=PC_MOTION_COUNT) return;
	if (!clips[movement] && movement>=PC_FIGHT) movement=PC_IDLE;
	if (!clips[movement] && movement>=PC_SEATED) {
		current=-1;
		playback.duration=playback.time=1;
		return;
	}
	if (!clips[movement]) movement=clips[PC_TREAD] ? PC_TREAD : PC_IDLE;
	if (movement!=current) {
		previous=playback;
		blendTime=current<0 || current>=PC_SEATED || movement>=PC_SEATED ? 0.f : Transition;
		if (current==PC_IDLE && (movement==PC_RUN || movement==PC_SPRINT)) blendTime=.05f;
		if (!anim::play(playback,&skeleton,animstore::entry(clips[movement]))) return;
		playback.extractRoot=movement<PC_OPEN_L || movement>=PC_FIGHT;
		playback.loop=movement<PC_OPEN_L || movement==PC_FIGHT;
		current=movement;
		ticks=0;
	}
	// Keep the mouth above the surface as the body rotates into a stroke.
	const float target=movement==PC_CRAWL || movement==PC_BREAST ? .22f : 0.f;
	swimLift+=(target-swimLift)*fminf(1.f,seconds*16.f);
	ticks+=60*seconds;
	anim::advance(playback,int(ticks));
	if (blendTime>0) {
		anim::advance(previous,int(ticks));
		blendTime=fmaxf(0,blendTime-seconds);
	}
	ticks-=int(ticks);
}

extern "C" void pc_actor_draw(const unsigned char light[3]) {
	if (current<0) return;
	anim::Local locals[N],prior[N];
	const anim::Local* poses[]={locals,prior};
	const s32 oldWeight=lroundf(4096.f*blendTime/Transition);
	const s32 weights[]={4096-oldWeight,oldWeight};
	s32 world[N*12];
	anim::sampleLocal(&skeleton,playback,locals);
	if (oldWeight) anim::sampleLocal(&skeleton,previous,prior);
	anim::blendWorld(&skeleton,poses,weights,oldWeight ? 2 : 1,world);
	anim::shoulderBoneRotation(world,shoulders);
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
	glPopMatrix();
}

extern "C" void pc_actor_close() {
	if (archive) fclose(archive);
	img_free(entries);
	archive=nullptr; entries=nullptr;
	for (auto& c:clips) { if (c) animstore::release(c); c=nullptr; }
	for (auto& p:parts) { mem::free(p.vertices); dff_free_model(&p.model); p={}; }
	glDeleteTextures(5,textures);
	memset(textures,0,sizeof textures);
	mem::free(skeleton.bindQ);
	skeleton={}; current=-1; job=0; lift=swimLift=0;
}

namespace pc_ped {
namespace {
struct Civilian {
	Part part;
	anim::Skeleton rig;
	anim::Node bones[N];
	s32 local[N*12],positions[N*3];
	GLuint materials[16];
	float height;
	animstore::Clip* motions[MotionCount];
	anim::Player driver;
	anim::Local standing[N];
} civilians[Models];
}

bool loadModel(original_world& world,int slot,const pedparse_ide_entry& def) {
	auto& m=civilians[slot];
	auto& p=m.part;
	ide_object object{};
	memcpy(object.name,def.model,sizeof object.name);
	if (!original_world_load_mesh(&world,&object,&p.model) || !p.model.geometry_count) return false;
	p.mesh=p.model.geometries;
	if (!preparePart(p) || !makeSkeleton(p,m.rig,m.bones,m.local,m.positions)) return false;
	const auto& g=*p.mesh;

	if (g.material_count>16) return false;
	bool textured=false;
	for (unsigned i=0;i<g.material_count;i++) {
		const auto* name=g.materials[i].texture;
		Image image;
		if (!*name || !original_world_load_texture(&world,def.txd,name,&image.data,&image.w,&image.h)) continue;
		glGenTextures(1,&m.materials[i]);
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
	                     "HIT_front","FightA_1","KO_skid_back"};
	static_assert(sizeof names/sizeof *names==MotionCount);
	for (int i=0;i<MotionCount;i++) m.motions[i]=animstore::acquire(block,names[i]);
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
	return true;
}

void releaseModels() {
	for (auto& m:civilians) {
		for (auto* clip:m.motions) if (clip) animstore::release(clip);
		glDeleteTextures(16,m.materials);
		mem::free(m.part.vertices);
		dff_free_model(&m.part.model);
		mem::free(m.rig.bindQ);
		m={};
	}
}

void animate(int slot,Motion motion,anim::Player& playback,bool restart) {
	auto& m=civilians[slot];
	if (restart) {
		auto* clip=m.motions[motion];
		if (!clip) clip=m.motions[motion==Run ? Walk : Idle];
		anim::play(playback,&m.rig,animstore::entry(clip));
		playback.extractRoot=motion!=Pulled;
		playback.loop=motion!=Pulled && motion!=Rise && motion<Hurt;
	}
	anim::advance(playback,1);
}

void render(int slot,const State& state,anim::Player& playback,const unsigned char light[3]) {
	auto& m=civilians[slot];
	anim::Local locals[N];
	const anim::Local* poses[]={locals};
	const s32 weights[]={4096};
	s32 world[N*12];
	if (state.motion==Chat && m.motions[Chat]) {
		// IDLE_chat only animates the upper body. Keep the idle root and legs.
		memcpy(locals,m.standing,m.rig.numBones*sizeof(*locals));
		anim::Local* base=locals;
		anim::overlayRotations(&m.rig,playback,&base,1);
	} else anim::sampleLocal(&m.rig,playback,locals);
	anim::blendWorld(&m.rig,poses,weights,1,world);
	if (state.motion!=Seated && state.motion!=Pulled) drawShadow(state);
	glPushMatrix();
	if (state.motion!=Seated) {
		glTranslatef(state.x,state.z+m.height,-state.y);
		glRotatef(state.heading*57.29578f,0,1,0);
		glRotatef(-90,1,0,0);
	}
	glColor3ubv(light);
	glEnable(GL_TEXTURE_2D);
	drawPart(m.part,m.materials[0],m.rig,world,m.materials);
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
