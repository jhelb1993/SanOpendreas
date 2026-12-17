#include "platform/pc/pedestrians.h"
extern "C" {
#include "platform/pc/gameplay.h"
}
#include "platform/pc/car.h"
#include "game/collision.h"
#include "audio/aepedaudio.h"
#include "audio/audioengine.h"
#include "game/player.h"
#include "game/timecycle.h"
#include "game/waterlevel.h"
#include <math.h>
#include <stdio.h>

namespace {
static float vertical, accumulator, stride;
static bool leftFoot;
static bool grounded, jump, swimming;
static struct { float x,y,z; } safe;
static unsigned drySteps;
struct Combat {
	int punch,frame,queued,hurt;
	bool held;
} combat;

bool outside(float x,float y,float z) {
	return !(fabsf(x)<=3200 && fabsf(y)<=3200 && z>=-100 && z<=1500);
}

void recover() {
	auto& p=player::g;
	p.x=safe.x; p.y=safe.y; p.z=safe.z; p.speed=0;
	combat={};
	vertical=accumulator=0;
	swimming=jump=false;
	grounded=true;
	drySteps=0;
	col::resetScene();
	pc_actor_tick(PC_IDLE,0);
}
constexpr float Step=1.f/60.f;

void camera(pc_world_view& view) {
	const auto& p=player::g;
	const float pivot[]={p.x,p.y,p.z+(swimming ? 1.65f : 1.15f)};
	const float back=4.3f*cosf(view.pitch);
	const float goal[]={p.x-back*sinf(view.yaw),p.y-back*cosf(view.yaw),pivot[2]+4.3f*sinf(view.pitch)};
	col::Hit hit;
	float t=1;
	if (col::castSegment(pivot,goal,hit)) t=fmaxf(.02f,hit.t-.065f);
	// Hide the local body when a wall forces the eye inside the torso.
	view.draw_actor=4.3f*t>.65f ? pc_actor_draw : nullptr;
	view.x=pivot[0]+t*(goal[0]-pivot[0]);
	view.y=pivot[1]+t*(goal[1]-pivot[1]);
	view.z=pivot[2]+t*(goal[2]-pivot[2]);
	float level;
	if (swimming && water::levelAt(view.x,view.y,level)) view.z=fmaxf(view.z,level+.22f);
}

// CTaskSimpleFight, UNARMED_1 timings at 60 Hz.
int fight(const pc_actions& input,float yaw) {
	auto& p=player::g;
	auto& c=combat;
	if (p.health<=0) return PC_DOWN;
	if (c.hurt) {
		--c.hurt;
		return PC_HURT;
	}
	if (!grounded || swimming || (jump && !c.frame)) {
		c.frame=c.queued=0;
		return -1;
	}
	constexpr int contact[]={10,16,20},chain[]={20,34,40},end[]={26,46,52},damage[]={18,24,32};
	bool start=(c.queued || input.attack) && (!c.frame || c.frame>=chain[c.punch]);
	if (start || (!c.frame && input.aim)) {
		p.heading=-yaw;
		if (auto* t=pc_ped::lookup(pc_ped::target(p.heading,input.aim ? 5.f : 1.65f)))
			p.heading=atan2f(p.x-t->x,t->y-p.y);
	}
	if (start) {
		c.punch=c.frame ? (c.punch+1)%3 : 0;
		c.frame=c.queued=0;
	} else if (c.queued) --c.queued;
	if (!start && !c.frame) return input.aim ? PC_FIGHT : -1;
	if (++c.frame==4 && audio::enabled()) aeped::swing(0,{p.x,p.y,p.z+1});
	if (c.frame==contact[c.punch]) pc_ped::strike(p.heading,damage[c.punch]);
	if (c.frame>=end[c.punch]) c.frame=0;
	return PC_PUNCH1+c.punch;
}

void advance(const pc_actions& input,float yaw) {
	auto& p=player::g;
	const bool wasAirborne=!grounded && !swimming;
	const int action=fight(input,yaw);
	const float v=action>=PC_PUNCH1 ? 0 : swimming ? (input.sprint ? 4.8f : 2.8f) : input.walk ? 2.6f : input.sprint ? 7.4f : 4.5f;
	const float dx=input.world_x*v*Step,dy=input.world_y*v*Step;
	const float x=p.x,y=p.y;
	if (action<0 && (dx || dy)) p.heading=atan2f(-dx,dy);
	if (jump && grounded && action<0) {
		vertical=8.5f/70.f*50.f;
		grounded=false;
	}
	jump=false;
	p.x+=dx; p.y+=dy;
	pc_ped::separate(p.x,p.y,p.z);
	pc_car::separate(p.x,p.y,p.z);
	// Collision queries quantize positions to 1/128 m. Preserve sub-grid
	// movement whenever the sphere did not actually hit anything.
	for (float offset:col::PED_SPHERE_Z) {
		float sx=p.x,sy=p.y;
		if (col::pushSphere(sx,sy,p.z+offset,col::PED_RADIUS)) { p.x=sx; p.y=sy; }
	}
	p.speed=hypotf(p.x-x,p.y-y)/Step;
	vertical-=20.f*Step;
	float next=p.z+vertical*Step;
	col::Hit hit;
	if (vertical>0) {
		const float start[]={p.x,p.y,p.z+1.75f};
		const float end[]={p.x,p.y,next+1.8f};
		if (col::castSegment(start,end,hit)) { vertical=0; next=p.z; }
	}
	const float rise=grounded || swimming ? .38f : .04f;
	grounded=vertical<=0 && col::groundAt(p.x,p.y,p.z+rise,next-.06f,hit) && hit.nz>.55f;
	// CPlayerPed surface swimming. Shallow ground and bridges take priority.
	float level=0;
	const bool wet=water::levelAt(p.x,p.y,level);
	const float surface=level-1.25f;
	swimming=wet && vertical<=0 && next<=surface+.04f && (swimming || p.z>=surface-.5f)
	         && (!grounded || hit.z<surface);
	if (audio::enabled()) {
		const aeped::Pos at{p.x,p.y,p.z+1};
		if (grounded && wasAirborne && vertical< -3) aeped::landing(vertical< -12,hit.surface,at);
		if (grounded && p.speed>.2f) {
			stride+=p.speed*Step;
			if (stride>=.65f+.14f*p.speed) {
				stride=0;
				leftFoot=!leftFoot;
				aeped::footstep(leftFoot,input.walk ? -6.f : 0.f,1,hit.surface,at);
			}
		} else stride=0;
	}
	if (swimming) {
		p.z=surface;
		grounded=false;
		vertical=0;
	} else if (grounded) {
		p.z=hit.z;
		vertical=0;
		timecycle::setSurfaceLight(hit.light);
	} else p.z=next;
	if (grounded && (!wet || p.z>level+.05f) && hit.nz>.8f && !outside(p.x,p.y,p.z)) {
		if (++drySteps>=30) { safe={p.x,p.y,p.z}; drySteps=0; }
	} else drySteps=0;
	const int motion=action>=0 && (!p.speed || action!=PC_FIGHT) ? action : swimming ? (p.speed<.1f ? PC_TREAD : input.sprint ? PC_CRAWL : PC_BREAST)
	                          : !grounded ? PC_JUMP : p.speed<.1f ? PC_IDLE :
	                            input.walk ? PC_WALK : input.sprint ? PC_SPRINT : PC_RUN;
	pc_actor_tick(motion,Step);
}
}

void pc_ped::playerHit() {
	const auto& p=player::g;
	aeped::sayPain(aeped::PAIN_CJ_BOXING,{p.x,p.y,p.z+1});
	combat={};
	combat.hurt=18;
}

namespace player { bool isSwimming() { return swimming; } }

extern "C" int pc_walk_spawn(pc_world_view* view) {
	auto& p=player::g;
	p.x=2495; p.y=-1664; p.z=13; p.heading=0; p.speed=0;
	if (!col::initStep()) return 0;
	col::Hit hit;
	if (!col::groundAt(p.x,p.y,p.z+2,p.z-5,hit)) return -1;
	p.z=hit.z;
	p.health=p.maxHealth=100; p.money=0;
	p.armour=0; p.maxArmour=100;
	combat={};
	vertical=accumulator=0;
	jump=swimming=false; grounded=true;
	safe={p.x,p.y,p.z}; drySteps=0;
	view->yaw=0; view->pitch=.18f;
	camera(*view);
	fprintf(stderr,"Spawn: %.2f %.2f %.2f, %u nearby colliders\n",p.x,p.y,p.z,col::stats().nearCount);
	return 1;
}

extern "C" void pc_walk_move(pc_world_view* view,const pc_actions* input,float turn,float look,float dt) {
	auto& p=player::g;
	dt=fminf(dt,.1f);
	pc_world_move(view,0,0,turn,-look,0,dt);
	view->pitch=fminf(1.12f,fmaxf(-.35f,view->pitch));
	if (outside(p.x,p.y,p.z)) recover();
	col::update(p.x,p.y,p.z);
	jump|=input->jump!=0;
	if (input->attack && !combat.held) combat.queued=12;
	combat.held=input->attack;
	if (!col::nearPending()) {
		accumulator+=dt;
		while (accumulator>=Step) {
			advance(*input,view->yaw);
			accumulator-=Step;
			if (outside(p.x,p.y,p.z)) { recover(); break; }
		}
	}
	camera(*view);
}

extern "C" void pc_walk_restart(pc_world_view* view,float x,float y,float z,float heading) {
	safe={x,y,z};
	recover();
	player::g.heading=heading;
	view->yaw=-heading;
	view->pitch=.18f;
	camera(*view);
}

extern "C" void pc_walk_resume(float x,float y,float z) {
	auto& p=player::g;
	p.x=x; p.y=y; p.z=z; p.speed=0;
	combat={};
	vertical=accumulator=0;
	jump=swimming=false;
	grounded=true;
	drySteps=0;
	pc_actor_tick(PC_IDLE,0);
}

extern "C" void pc_walk_camera(pc_world_view* view,float turn,float look,float dt) {
	pc_world_move(view,0,0,turn,-look,0,dt);
	camera(*view);
}
