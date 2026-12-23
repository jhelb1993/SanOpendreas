#include "game/sprint_energy.h"
#include "game/combat_rules.h"
#include "game/pedmove_core.h"
#include "platform/pc/fight.h"
#include "platform/pc/parachute.h"
#include "platform/pc/jetpack.h"
#include "engine/input_bits.h"
#include "platform/pc/climb.h"
#include "platform/pc/weapons.h"
#include "platform/pc/multiplayer.h"
#include "multiplayer/coordinates.h"
#include "platform/pc/pedestrians.h"
extern "C" {
#include "platform/pc/gameplay.h"
}
#include "platform/pc/car.h"
#include "platform/pc/scm.h"
#include "platform/pc/surf_pose.h"
#include "game/scm_rules.h"
#include "game/scm_vm.h"
#include "game/collision.h"
#include "audio/aepedaudio.h"
#include "audio/audioengine.h"
#include "game/player.h"
#include "game/world.h"
#include "game/timecycle.h"
#include "game/waterlevel.h"
#include <math.h>
#include <initializer_list>
#include <stdio.h>

namespace {
static float vertical, accumulator;
static bool grounded, jump, swimming;
struct Movement {
    bool frameArrival,takeoff;
    bool duck,duckEdge,diveEdge,diving,surfacing;
    int swim,drowning,climb,total,reach,pull;
    float x,y,z,tx,ty,tz,crest,travelOffset,gunSide,gunForward;
    player::Grip hands[2];
    bool falling;
    bool fightFall;
    int recovery,hold,roll,rollFrame,rollout,shiftTicks;
    float exitSpeed;
    int deck, objectSupport;
    float anchor[3], objectAnchor[3];
    float jetX,jetY,launchX,launchY;
    bool skydive,open;
    float drift;
    bool flare;
    int thrust;
    bool rollHeld;
} move;

static struct { float x,y,z; } safe;
static unsigned drySteps;
struct Combat {
	int stomp,punch,frame,queued,hurt,weapon,group,mask,recover,knifeTicks,knifeId;
	bool held;
} combat;

bool outside(float x,float y,float z) {
	if (mp_playing()) return !mp::inWorld(x,y,z+.9f);
	return !(fabsf(x)<=3200 && fabsf(y)<=3200 && z>=-100 && z<=1500);
}

void recover() {
	auto& p=player::g;
	p.x=safe.x; p.y=safe.y; p.z=safe.z; p.speed=0;
	combat={};
	vertical=accumulator=0;
	swimming=jump=false;
    pc_car::clearSurf(0);
    move={};
	grounded=true;
	drySteps=0;
	col::resetScene();
	pc_actor_tick(PC_IDLE,0);
}
static_assert(PC_WALK==int(pedmove::PEDMOVE_WALK) && PC_RUN==int(pedmove::PEDMOVE_RUN) &&
              PC_SPRINT==int(pedmove::PEDMOVE_SPRINT));
constexpr float Step=1.f/60.f;

void camera(pc_world_view& view) {
	const auto& p=player::g;
	const float pivot[]={p.x,p.y,p.z+(swimming ? 1.65f : move.duck ? .8f : move.open ? 2.45f : 1.15f)};
	if (pc_weapons::aiming() || (pc_scm::mountedCar() && pc_weapons::armed())) {
		float eye[3];
		pc_weapons::aimEye(view.yaw,view.pitch,eye);
		view.x=eye[0]; view.y=eye[1]; view.z=eye[2];
		view.draw_actor=hypotf(view.x-p.x,view.y-p.y)>.65f ? pc_actor_draw : nullptr;
		return;
	}
	const float distance=move.open ? 9.f : move.skydive ? 6.f : 4.3f;
	const float back=distance*cosf(view.pitch);
	float goal[3]={0,0,pivot[2]+distance*sinf(view.pitch)};
	auto clearance=[&](float yaw) {
		goal[0]=p.x-back*sinf(yaw);
		goal[1]=p.y-back*cosf(yaw);
		col::Hit hit;
		return col::castCamera(pivot,goal,hit) ? fmaxf(.02f,hit.t-.065f) : 1.f;
	};
	float t=clearance(view.yaw);
	// At an interior doorway the wall is often directly behind the spawn.
	// Choose a clear view once the destination collision has arrived.
	if (move.frameArrival && !col::nearPending()) {
		move.frameArrival=false;
		const float initial=view.yaw;
		for (int side : {1,-1,2,-2,3,-3,4}) {
			if (distance*t>=2.5f) break;
			const float yaw=initial+side*.78539816f;
			const float candidate=clearance(yaw);
			if (candidate>t) { view.yaw=yaw; t=candidate; }
		}
		goal[0]=p.x-back*sinf(view.yaw);
		goal[1]=p.y-back*cosf(view.yaw);
	}
	// Hide the local body when a wall forces the eye inside the torso.
	view.draw_actor=distance*t>.65f ? pc_actor_draw : nullptr;
	view.x=pivot[0]+t*(goal[0]-pivot[0]);
	view.y=pivot[1]+t*(goal[1]-pivot[1]);
	view.z=pivot[2]+t*(goal[2]-pivot[2]);
	float level;
	if (swimming && !move.diving && !move.surfacing && water::levelAt(view.x,view.y,level)) view.z=fmaxf(view.z,level+.22f);
}

// CTaskSimpleFight, UNARMED_1 timings at 60 Hz.
int fight(const pc_actions& input,float& yaw,float& pitch) {
	auto& p=player::g;
	auto& c=combat;
	if (p.health<=0) return PC_DOWN;
	if (c.hurt) {
		--c.hurt;
		return PC_HURT;
	}
    if (!mp_playing() || p.weaponType!=4 || swimming || !grounded) c.knifeTicks=0;
    if (c.knifeTicks && c.knifeTicks<134 && (mp_typing() || mp_modal() ||
        !mp_game::controllable() || mp_game::knifeTarget(p.heading)!=c.knifeId)) {
        c={};
        c.recover=5;
        return PC_KNIFE_IDLE;
    }
    if (c.knifeTicks) {
        // CTaskSimpleStealthKill. KNIFE.IFP victim contact ends at tick
        // 134, while the attacker finishes the follow-through at 160.
        if (++c.knifeTicks==134) mp_game::finishKnife(c.knifeId,p.heading);
        if (c.knifeTicks>=160) { c.knifeTicks=0; c.recover=5; }
        c.queued=0;
        return PC_STEALTH;
    }
    if (mp_playing() && !c.frame && !input.attack && !input.aim &&
        !input.world_x && !input.world_y && grounded && !swimming && mp_game::knifeVictim())
        return PC_STABBED;
    if (!grounded || swimming || (jump && !c.frame)) {
		c.frame=c.queued=0;
		return -1;
	}
	{
		pc_actions action=input;
		action.attack|=c.queued!=0;
		pc_weapons::tick(action,yaw,pitch);
		if (pc_weapons::armed()) {
			c.queued=c.frame=0;
			if (pc_weapons::aiming()) { p.heading=-yaw; return PC_FIGHT; }
			return -1;
		}
	}
	constexpr int end[]={26,46,52};
	// melee.dat KNIFE hit and chain times are in 30 Hz units.
    constexpr int bladeHit[]={16,18,20},bladeChain[]={40,48,52},bladeEnd[]={60,56,52};
    bool knife=mp_playing() && p.weaponType==4;
    bool grenade=mp_playing() && p.weaponType==16;
    int group=pc_fight::active();
    int mask=mp_playing() || p.weaponType ? 7 : pc_scm::rules().playerCombat.moves;
    if (c.weapon!=p.weaponType || c.group!=group || c.mask!=mask) {
        c.recover=c.frame=c.punch=0; c.weapon=p.weaponType; c.group=group; c.mask=mask;
    }
    // Give repeated single-move attacks a distinct idle packet so peers
    // can restart the same one-shot animation.
    if (c.recover>0) { --c.recover; return PC_FIGHT; }
    auto chainAt=[&] {
        if (!group) return knife ? bladeChain[c.punch] : melee::chainTicks(melee::move(0,c.punch));
        return melee::chainTicks(pc_fight::move(group,c.punch));
    };
    if (grenade && !c.frame && !p.weapon.total) return -1;
    bool start=(c.queued || input.attack) && (!c.frame ||
        (!grenade && !c.stomp && c.frame>=chainAt() && (!group || pc_fight::next(group,mask,c.punch)>=0)));
	if (start || (!c.frame && input.aim)) {
		p.heading=-yaw;
		if (combat_rules::assisted(mp_playing(),input.free_aim)) if (auto* t=pc_ped::lookup(pc_ped::target(p.heading,input.aim ? 5.f : 1.65f)))
			p.heading=atan2f(p.x-t->x,t->y-p.y);
	}
    if (start && !c.frame && knife && input.aim && !move.duck) {
        c.knifeId=mp_game::knifeTarget(p.heading);
        if (c.knifeId>=0) {
            c.queued=0;
            c.knifeTicks=1;
            return PC_STEALTH;
        }
    }
	if (start) {
        c.stomp=!mp_playing() && !p.weaponType ? pc_ped::floorTarget(p.heading) : 0;
		c.punch=pc_fight::next(group,mask,c.frame ? c.punch : -1);
        if (c.punch<0) c.punch=pc_fight::next(group,mask,-1);
		c.frame=c.queued=0;
	} else if (c.queued) --c.queued;
	if (!start && !c.frame) return input.aim ? (knife ? PC_KNIFE_IDLE : PC_FIGHT) : -1;
	if (++c.frame==4 && audio::enabled()) aeped::swing(knife ? 4 : 0,{p.x,p.y,p.z+1});
	if (grenade && c.frame<24) mp_game::windup(p.heading,pitch);
    if (c.stomp) {
        const auto& kick=melee::move(0,melee::MOVE_GROUND);
        if (c.frame==melee::hitTicks(kick)) pc_ped::strike(p.heading,kick.damage,false,c.stomp);
        if (c.frame>=melee::chainTicks(kick)) { c.frame=c.stomp=0; c.recover=5; }
        return PC_STOMP;
    }
    const auto& hit=pc_fight::move(group,c.punch);
    if (c.frame==(grenade ? 24 : !group && knife ? bladeHit[c.punch] : melee::hitTicks(hit))) {
        if (!mp_playing()) pc_ped::strike(p.heading,hit.damage,hit.hitType==1 || hit.hitType==2);
        else if (p.weaponType==16) {
            auto& inv=*pc_weapons::inventory(1);
            if (inv.ammo(16)>0) {
                mp_game::strike(p.heading,16,pitch);
                pc_weapons::setAmmo(1,16,inv.ammo(16)-1);
            }
        } else mp_game::strike(p.heading,p.weaponType,pitch);
    }
	int action=grenade ? (c.frame<=12 ? PC_WINDUP : PC_THROW) :
               (knife ? PC_KNIFE1 : PC_PUNCH1)+c.punch;
    int finish=grenade ? 64 : (knife ? bladeEnd : end)[c.punch];
    if (group) {
        finish=pc_fight::duration(group,c.punch);
        if (finish<=melee::hitTicks(hit)) finish=melee::hitTicks(hit)+12;
        if (chainAt()<198 && finish<=chainAt()) finish=chainAt()+1;
    }
    if (c.frame>=finish) {
        c.frame=0;
        if (!p.weaponType && pc_fight::next(group,mask,-1)==c.punch) c.recover=5;
    }
    return action;
}

// CTaskSimpleClimb. Positions are measured from the lip, not from the
// point where Jump was pressed. Times are PED key times at 60 Hz.
static float ease(float frame,float start,float end) {
    float t=fmaxf(0,fminf(1,(frame-start)/(end-start)));
    return t*t*(3-2*t);
}

void pullUp() {
    auto& p=player::g;
    const int frame=move.total-move.climb+1;
    const int pull=frame-move.reach;
    const int stand=pull-move.pull;
    const bool vault=move.crest>move.tz;
    const float height=move.crest-move.z;
    const float edge=fminf(height,1.02f);
    float along=-.16f,below=edge;
    int motion;
    if (pull<=0) {
        motion=PC_REACH;
        below=height-(height-2.02f)*ease(frame,10,30);
    } else if (stand<=0) {
        motion=PC_PULL_UP;
        // The arms extend as the knees tuck in. Keep the hands at the
        // wall while the hips swing away and return to the lip.
        float t=pull/52.f;
        along-=.37f*sinf(t*3.14159265f);
        below=fminf(height,edge+1.f-ease(pull,-5,49));
    } else if (vault) {
        motion=PC_VAULT;
        // One hand remains planted until the trailing leg clears the fence.
        along=-.16f-.09f*ease(stand,0,16)+.7f*ease(stand,26,58);
        const float lift=ease(stand,12,40);
        // Let low obstacles delay the upward swing until the free
        // hand releases, keeping the supporting arm within reach.
        const float peak=fminf(edge-.04f,.64f);
        below=fminf(edge-.04f*lift,1.02f-.38f*lift);
        below+=(edge-.16f-peak)*ease(stand,42,58);
        below=fminf(below,height-fmaxf(0,move.tz-move.z)*ease(stand,18,42));
    } else if (stand<=48) {
        motion=PC_STAND_UP;
        along+=.45f*ease(stand,14,48);
        // Low boxes need a later lift. Keep the planted foot on the
        // ground until the stand clip reaches the actual lip height.
        below=fminf(edge,1.02f*(1-ease(stand,9,40)));
    } else {
        motion=PC_CLIMB_FINISH;
        along=.29f+.16f*ease(stand,48,60);
        below=0;
    }
    const float approach=ease(frame,0,move.reach ? 26 : 14);
    const float back=.45f-along;
    p.x=move.x+(move.tx+sinf(p.heading)*back-move.x)*approach;
    p.y=move.y+(move.ty-cosf(p.heading)*back-move.y)*approach;
    p.z=move.z+(height-below)*ease(frame,0,14);
    p.speed=0;
    pc_actor_tick(motion,Step);
    if (!--move.climb) {
        grounded=!vault || p.z<=move.tz;
        if (grounded) p.z=move.tz;
        else vertical=-1.5f;
    }
}

// CTaskComplexInAirAndLand, CTaskSimpleFall and CTaskSimpleGetUp.
// SA speeds use 50 simulation units per second. The impact impulse itself
// is not reversed in CPed::ProcessEntityCollision, so use the DS curve.
static void hardLanding(float speed) {
    auto& p=player::g;
    if (p.health<=0) return;
    const int loss=int(lroundf(fminf(200,(speed-12)*12*.33f)));
    if (loss>0 && pc_scm::rules().player.allows(scm::EntityRules::Collision)) {
        if (mp_playing()) mp_game::fall(loss);
        else p.health=fmaxf(0,p.health-loss);
        auto& damage=pc_scm::runtime().damage;
        damage.record(scm::Parent::Char,1,scm::Parent::Char,0);
        damage.setCause(scm::Parent::Char,1,scm::Fall);
    }
    combat={};
    move.duck=false;
    p.speed=0;
    if (p.health<=0) return;
    move.recovery=speed>20 ? PC_KNOCKDOWN : PC_COLLAPSE;
    move.hold=move.recovery==PC_KNOCKDOWN ? 42 : 0; // 700 ms after impact animation
}

static bool recovering() {
    if (!move.recovery) return false;
    if (pc_actor_motion()==move.recovery && pc_actor_phase()>=1) {
        if (move.hold) { if (move.hold>0) --move.hold; }
        else if (move.fightFall && move.recovery==PC_KNOCKDOWN) move.recovery=PC_GETUP_FRONT;
        else if (move.recovery==PC_FALL_BACK) move.recovery=PC_GETUP;
        else if (move.recovery==PC_KNOCKDOWN || move.recovery==PC_JACKED) move.recovery=PC_GETUP;
        else { move.fightFall=false; move.recovery=0; return false; }
    }
    jump=move.duckEdge=move.diveEdge=false;
    combat.queued=0;
    pc_actor_tick(move.recovery,Step);
    return true;
}

// CTaskSimpleUseGun::ControlGunMove. The original timer uses 50 Hz units.
// Retain sub-threshold input across ticks so the command can build at 60 Hz.
static void gunStep(float heading,float& dx,float& dy) {
    const float s=sinf(heading),c=cosf(heading);
    const float scale=1.f/fmaxf(1.f,hypotf(dx,dy));
    auto ramp=[](float current,float target) {
        constexpr float delta=.07f*50*Step;
        return fmaxf(current-delta,fminf(current+delta,target));
    };
    float side=move.gunSide=ramp(move.gunSide,(dx*c+dy*s)*scale);
    float forward=move.gunForward=ramp(move.gunForward,(dy*c-dx*s)*scale);
    float sum=fabsf(side)+fabsf(forward);
    dx=dy=0;
    float rate=pc_weapons::aimRate();
    if (!rate || sum<.1f) return;
    // Blend the cycle displacements using the task's absolute axis weights.
    float amount=Step*rate*fminf(1.f,hypotf(side,forward))/sum;
    side*=amount*pc_weapons::gunStrideSpeed(side<0 ? PC_GUN_LEFT : PC_GUN_RIGHT);
    forward*=amount*pc_weapons::gunStrideSpeed(forward<0 ? PC_GUN_BACK : PC_GUN_FWD);
    dx=c*side-s*forward;
    dy=s*side+c*forward;
}

void advance(const pc_actions& controls,float& yaw,float& pitch) {
	auto& p=player::g;
	const auto& rules=pc_scm::rules();
    if (p.health<=0) move={};
    if (recovering()) return;
    pc_actions input=move.rollout ? pc_actions{} : controls;
    // Filter before fight() so weapon suppression, gait and speed agree.
    const bool offline=!mp_playing() && !mp_connecting();
    if (offline && (!rules.controls.sprint ||
        (player::sprintEnergy.spent && !rules.controls.neverTired))) input.sprint=0;
    if (move.rollout) jump=move.duckEdge=move.diveEdge=false;
    const bool flying=pc_jetpack::active();
    auto& gear=*pc_weapons::inventory(1);
    if (flying || swimming || grounded || !p.health) move.skydive=move.open=false;
    if (!flying && !swimming && !grounded && p.health>0 && !move.climb && vertical< -8.f && move.falling)
        move.skydive=true;
    if (move.open && !gear.has(46)) move.open=false;
    // player::ACT_GLIDE / ACT_PARACHUTE. Fire or a fresh jump deploys
    // the pack in a sustained fall, never during a normal running jump.
    if (move.skydive && !move.open && gear.has(46) && (jump || combat.queued)) {
        move.open=true;
        gear.selected=46;
        pc_weapons::changed(1,46);
    }
    if (flying || move.skydive) {
        move.climb=move.roll=move.swim=0;
        move.duck=move.duckEdge=move.diveEdge=move.diving=move.surfacing=move.falling=false;
        jump=swimming=false;
        combat={};
        combat.held=input.attack;
    } else move.jetX=move.jetY=0;
    if (move.climb) { move.takeoff=jump=false; move.duckEdge=false; pullUp(); return; }
    const bool toggle=move.duckEdge && rules.controls.duck && p.health>0;
    move.duckEdge=false;
    move.duck=pedmove::crouch(move.duck,toggle,grounded && !rules.playerCombat.noDuck,input.sprint,jump);
    if (jump && !combat.frame && !combat.hurt && (grounded || swimming)) {
        if (input.world_x || input.world_y) p.heading=atan2f(-input.world_x,input.world_y);
        if (player::scriptClimb()) { move.takeoff=false; pullUp(); return; }
    }
    if (swimming && move.diveEdge && p.health>0) {
        move.diving=!move.diving;
        move.surfacing=!move.diving;
        move.swim=move.diving ? 3 : 5;
    }
    move.diveEdge=false;
    // CTaskSimpleDuck::ControlDuckMove. Latch one roll per sideways press.
    float rollX=0,rollY=0;
    const bool canRoll=move.duck && !swimming && !combat.hurt && pc_weapons::armed();
    const float sideInput=input.world_x*cosf(yaw)-input.world_y*sinf(yaw);
    const float frontInput=input.world_y*cosf(yaw)+input.world_x*sinf(yaw);
    const bool rollPressed=canRoll && input.aim && fabsf(frontInput)<.1f && fabsf(sideInput)>=.9f;
    if (!canRoll) move.roll=0;
    else if (!move.roll && rollPressed && !move.rollHeld) {
        move.roll=sideInput<0 ? PC_ROLL_LEFT : PC_ROLL_RIGHT;
        move.rollFrame=0;
        p.heading=-yaw;
    }
    move.rollHeld=rollPressed;
    if (move.roll && !pc_weapons::rollDelta(move.roll,move.rollFrame++,rollX,rollY)) move.roll=0;
    const bool wasAirborne=!grounded && !swimming;
	int action=-1;
    if (!flying && !move.skydive && !move.rollout) action=fight(input,yaw,pitch);
    else if (flying && pc_jetpack::canShoot(p.weaponType)) {
        pc_weapons::tick(input,yaw,pitch);
        if (pc_weapons::aiming()) { action=PC_FIGHT; p.heading=-yaw; }
    }
	const float swimSpeed=(move.diving ? (input.sprint ? 3.8f : 2.6f) : (input.sprint ? 4.8f : 2.8f))
                          *rules.playerCombat.swimScale()/256.f;
    const bool gunMove=action==PC_FIGHT && pc_weapons::armed();
    float dx=input.world_x,dy=input.world_y;
    int chuteMotion=-1;
    if (move.skydive) {
        const float side=dx*cosf(yaw)-dy*sinf(yaw);
        const float forward=dx*sinf(yaw)+dy*cosf(yaw);
        const float turn=side*(move.open ? 1.4f : 1.f)*Step;
        p.heading=remainderf(p.heading-turn,6.2831853f);
        yaw+=turn;
        const int before=pc_actor_motion();
        bool opening=move.open && (before<PC_PARA_OPEN || (before==PC_PARA_OPEN && pc_actor_phase()<1.f));
        chuteMotion=move.open ? (opening ? PC_PARA_OPEN : side<-.25f ? PC_PARA_LEFT :
            side>.25f ? PC_PARA_RIGHT : forward<-.25f ? PC_PARA_BRAKE : PC_PARA_FLOAT) :
            (side<-.25f ? PC_DIVE_LEFT : side>.25f ? PC_DIVE_RIGHT : forward>.25f ? PC_DIVE_ACCEL : PC_SKYDIVE);
        const float speed=move.open ? (forward>.25f ? 8.5f : forward<-.25f ? 3.5f : 6.2f) : 2.f+4.f*forward;
        move.drift+=(speed-move.drift)*(move.open ? .09f : .035f);
        dx=-sinf(p.heading)*move.drift*Step;
        dy=cosf(p.heading)*move.drift*Step;
        if (move.open) {
            const float sink=forward>.25f ? -4.5f : -2.6f;
            vertical=fminf(sink,vertical+55.f*Step);
        }
    } else if (flying) {
        // Thrust and drag run at the same 60 Hz as the pedestrian solver.
        // Releasing the vertical controls brakes into a hover.
        const float speed=10.f/fmaxf(1.f,hypotf(dx,dy));
        move.jetX+=(dx*speed-move.jetX)*.085f;
        move.jetY+=(dy*speed-move.jetY)*.085f;
        dx=move.jetX*Step; dy=move.jetY*Step;
        const float target=move.thrust>0 ? fminf(6.f,fmaxf(0,1490.f-p.z)) : move.thrust*5.f;
        vertical+=(target-vertical)*.14f;
        if (fabsf(vertical)<.01f) vertical=0;
    } else if (move.roll) {
        move.gunSide=move.gunForward=0;
        dx=rollX*cosf(p.heading)-rollY*sinf(p.heading);
        dy=rollX*sinf(p.heading)+rollY*cosf(p.heading);
    } else if (gunMove && !move.duck) gunStep(p.heading,dx,dy);
    else if (move.duck && action<PC_PUNCH1) {
        // PlayerControlDucked turns into the movement direction when
        // untargeted. Both modes use the same CTaskSimpleDuck stride.
        move.gunSide=0;
        const float length=hypotf(dx,dy);
        if (!gunMove && length>.01f) p.heading=atan2f(-dx,dy);
        const float f=gunMove ? dy*cosf(p.heading)-dx*sinf(p.heading) : length;
        float target=fabsf(f)<.01f ? 0 : f/fmaxf(1.f,length);
        float cmd=move.gunForward=pedmove::duckCommand(move.gunForward,target,Step);
        float distance=0;
        if (fabsf(cmd)>.001f && (!gunMove || pc_weapons::aimRate()>0)) {
            float speed=pc_weapons::gunStrideSpeed(cmd>0 ? PC_DUCK_FWD : PC_DUCK_BACK);
            distance=copysignf(pedmove::duckStrideScale(cmd)*speed*Step,cmd);
        }
        dx=-sinf(p.heading)*distance;
        dy=cosf(p.heading)*distance;
    } else {
        move.gunSide=move.gunForward=0;
        const float v=action>=PC_PUNCH1 ? 0 : swimming ? swimSpeed :
                      pedmove::speed(pedmove::gait(true,input.walk,input.sprint))/pedmove::stickScale(input.walk);
        dx*=v*Step;
        dy*=v*Step;
    }
	const float x=p.x,y=p.y;
	if (!move.skydive && !move.duck && action<0 && (fabsf(dx)+fabsf(dy)>.0001f)) p.heading=atan2f(-dx,dy);
	// CTaskSimpleJump::Launch waits for the planted foot to leave the ground.
    const bool canJump=grounded && !swimming && !flying && action<0 && p.health>0 && !move.duck;
    const bool launch=canJump && move.takeoff && (pc_actor_motion()!=PC_LAUNCH || pc_actor_phase()>=1.f);
    move.takeoff=canJump && !launch && (jump || move.takeoff);
	if (launch) {
		vertical=pedmove::JumpSpeed;
		grounded=false;
	}
	jump=false;
    // SET_CHAR_VELOCITY (083C) uses metres per second, unlike the network vector.
    const bool launched=move.launchX || move.launchY;
    if (launched && !move.rollout) {
        dx=move.launchX*Step; dy=move.launchY*Step;
        const float drag=grounded ? .84f : .998f;
        move.launchX*=drag; move.launchY*=drag;
        if (hypotf(move.launchX,move.launchY)<.04f) move.launchX=move.launchY=0;
    } else if (move.rollout) {
        // CTaskSimpleCarJumpOut adds a decaying speed shift to the local
        // PED animation velocity for .45 s in cars and .733 s on saddles.
        float side=0,forward=0;
        pc_weapons::rollDelta(move.rollout,move.rollFrame,side,forward);
        if (move.rollFrame<move.shiftTicks) {
            move.exitSpeed*=powf(.96f,50*Step);
            forward+=move.exitSpeed*Step;
        }
        move.launchX=move.launchY=0;
        ++move.rollFrame;
        dx=side*cosf(p.heading)-forward*sinf(p.heading);
        dy=side*sinf(p.heading)+forward*cosf(p.heading);
    }
	p.x+=dx; p.y+=dy;
	if (!mp_playing()) pc_ped::separate(p.x,p.y,p.z);
    pc_car::separateWalker(p.x,p.y,p.z,x,y,move.deck,!grounded);
	// Collision queries quantize positions to 1/128 m. Preserve sub-grid
	// movement whenever the sphere did not actually hit anything.
	for (float offset:col::PED_SPHERE_Z) {
        if (move.duck) offset*=.65f;
		float sx=p.x,sy=p.y;
		if (col::pushSphere(sx,sy,p.z+offset,col::PED_RADIUS)) {
            p.x=sx; p.y=sy;
            if (flying) {
                move.jetX=(p.x-x)/Step;
                move.jetY=(p.y-y)/Step;
                if (hypotf(move.jetX,move.jetY)>10.f) move.jetX=move.jetY=0;
            }
        }
	}
    if (mp_playing()) {
        float vx=(p.x-x)/Step,vy=(p.y-y)/Step;
        if (mp_game::enforceBounds(p.x,p.y,p.z,vx,vy,vertical))
            pc_walk_launch(vx,vy,vertical);
    }
	p.speed=hypotf(p.x-x,p.y-y)/Step;
    move.travelOffset=(gunMove || move.roll || move.rollout || launched) && p.speed>.01f ? remainderf(atan2f(x-p.x,p.y-y)-p.heading,6.2831853f) : 0;
	const float priorVertical=vertical;
	if (!flying && !move.open) vertical=fminf(200.f,fmaxf(-55.f,vertical-pedmove::Gravity*Step*mp_game::gravityScale()));
	float next=p.z+(launch || pc_actor_motion()==PC_JUMP ? .5f*(priorVertical+vertical) : vertical)*Step;
	col::Hit hit;
	if (vertical>0) {
		const float start[]={p.x,p.y,p.z+1.75f};
		const float end[]={p.x,p.y,next+1.8f};
		if (col::castSegment(start,end,hit)) { vertical=0; next=p.z; }
	}
	const float rise=grounded || swimming ? .38f : .04f;
	grounded=vertical<=0 && col::groundAt(p.x,p.y,p.z+rise,next-.06f,hit) && hit.nz>.55f;
    float floor=grounded ? hit.z : next-.06f;
    move.deck=vertical<=0 ? pc_car::deckAt(p.x,p.y,p.z+.38f,floor) : 0;
    if (move.deck) {
        grounded=true;
        hit={};
        hit.z=floor; hit.nz=1; hit.light=0xff;
        pc_car::deckOffset(move.deck,move.anchor,p.x,p.y,floor);
    }
	// CPlayerPed surface swimming. Shallow ground and bridges take priority.
	float level=0;
	const bool wet=water::levelAt(p.x,p.y,level);
	const float surface=level-1.25f;
	if (flying && wet && next<level+.08f && (!grounded || hit.z<level)) {
        next=level+.08f;
        grounded=false;
        vertical=0;
    }
    swimming=!flying && wet && vertical<=0 && next<=surface+.04f && (swimming || p.z>=surface-.5f)
	         && (!grounded || hit.z<surface);
	if (wet && (move.diving || move.surfacing) && !outside(p.x,p.y,p.z)) {
        // Camera pitch controls descent while moving. Keep clearance over the seabed.
        float dz=move.surfacing ? 3.f : move.swim==3 ? -2.8f : -sinf(pitch)*p.speed;
        next=fminf(surface,fmaxf(level-60,p.z+dz*Step));
        col::Hit bottom;
        if (col::groundAt(p.x,p.y,p.z+.15f,next-.15f,bottom)) next=fmaxf(next,bottom.z+.15f);
        if (next<=surface) {
            swimming=true;
            grounded=false;
            if (next>=surface && dz>=0) move.diving=move.surfacing=false;
        } else move.diving=move.surfacing=false;
    }
    // CTaskSimpleInAir checks four metres below the body origin.
    // Ignore brief drops over steps and ordinary jumps.
    if (!flying && !grounded && !swimming && !move.falling && vertical< -5.f) {
        col::Hit floor{};
        move.falling=!col::groundAt(p.x,p.y,p.z+.04f,p.z-3.f,floor);
    }
    if (move.skydive && (grounded || swimming)) {
        if (move.open) {
            gear.remove(46);
            pc_weapons::changed(1,46);
            if (grounded && !swimming && vertical>=-12.f) move.flare=true;
        }
        move.skydive=move.open=false;
        move.drift=0;
        chuteMotion=-1;
    }
    const bool impact=!flying && grounded && !swimming && wasAirborne && vertical< -12;
    const float impactSpeed=-vertical;
    if (swimming || grounded) move.falling=false;
    if (!swimming) { move.diving=move.surfacing=false; move.swim=0; }
    if (move.diving || move.surfacing) {
        p.breath=fmaxf(0,p.breath-10*Step);
        if (!p.breath && rules.player.canDrown() && ++move.drowning>=5) {
            move.drowning=0;
            if (mp_playing()) mp_game::drown();
            else p.health=fmaxf(0,p.health-1);
        }
    } else {
        p.breath=fminf(p.maxBreath,p.breath+18*Step);
        move.drowning=0;
    }
    if (audio::enabled()) {
        const aeped::Pos at{p.x,p.y,p.z+1};
		if (grounded && !swimming && wasAirborne && vertical< -3) aeped::landing(vertical< -12,hit.surface,at);
	}
	if (swimming) {
        move.deck=0;
		p.z=move.diving || move.surfacing ? next : surface;
        if (move.diving) {
            if (move.swim==3 && pc_actor_motion()==PC_DIVE && pc_actor_phase()>=1) move.swim=4;
        } else move.swim=move.surfacing ? 5 : p.speed<.1f ? 0 : input.sprint ? 2 : 1;
		grounded=false;
		vertical=0;
	} else if (grounded) {
		p.z=hit.z;
		vertical=0;
		timecycle::setSurfaceLight(hit.light);
	} else p.z=next;
    if (mp_playing()) mp_game::standOnObject(grounded ? hit.onlineSlot : 0,p.x,p.y,p.z);
    move.objectSupport=0;
    scm::ObjectPose support;
    if (grounded && !swimming && !move.deck && hit.object && pc_scm::supportPose(hit.object,support)) {
        move.objectSupport=hit.object;
        mp_game::supportOffset(support,p.x,p.y,p.z,move.objectAnchor);
    }
    if (grounded && !hit.onlineSlot && !move.objectSupport && !move.deck && (!wet || p.z>level+.05f) && hit.nz>.8f && !outside(p.x,p.y,p.z)) {
		if (++drySteps>=30) { safe={p.x,p.y,p.z}; drySteps=0; }
	} else drySteps=0;
    if (impact || swimming || move.skydive) move.rollout=0;
    if (move.rollout) {
        if (grounded && pc_actor_motion()==move.rollout && pc_actor_phase()>=1) {
            move.rollout=0;
            move.launchX=move.launchY=p.speed=0;
            move.recovery=PC_GETUP_FRONT;
            recovering();
        } else pc_actor_tick(move.rollout,Step);
        return;
    }
    if (impact) {
        hardLanding(impactSpeed);
        if (recovering()) return;
    }
    const int previous=pc_actor_motion();
    const bool landing=grounded && wasAirborne && impactSpeed>3;
    const bool follow=(previous==PC_LAND || previous==PC_PLANT) && pc_actor_phase()<1.f;
    const int land=landing ? (pedmove::runningLanding(p.speed*.5f,input.world_x || input.world_y) ? PC_LAND : PC_PLANT) : follow ? previous : -1;
    const int duck=p.speed<=.1f ? PC_DUCK : move.gunForward<0 ? PC_DUCK_BACK :
        mp_playing() && input.walk && !gunMove ? PC_SNEAK : PC_DUCK_FWD;
    const float side=-sinf(move.travelOffset),forward=cosf(move.travelOffset);
    const int strafe=fabsf(side)>fabsf(forward) ? (side>0 ? PC_GUN_RIGHT : PC_GUN_LEFT) :
                     forward<0 ? PC_GUN_BACK : PC_GUN_FWD;
    if (move.flare && (swimming || !grounded || (!wasAirborne && p.speed>.1f) || action>=0 || flying ||
        (previous==PC_PARA_LAND && pc_actor_phase()>=1))) move.flare=false;
    const int motion=p.health<=0 ? PC_DOWN : flying ? PC_JETPACK : chuteMotion>=0 ? chuteMotion :
        move.flare ? PC_PARA_LAND : action>=0 && action!=PC_FIGHT ? action :
        swimming ? (move.swim==3 ? PC_DIVE : move.diving || move.surfacing ?
            (p.speed<.1f ? PC_GLIDE : PC_UNDER) : p.speed<.1f ? PC_TREAD : input.sprint ? PC_CRAWL : PC_BREAST)
        : move.roll ? move.roll : move.duck ? duck : action==PC_FIGHT && !p.speed && !pc_weapons::armed() ? PC_FIGHT
	                          : move.takeoff && grounded ? PC_LAUNCH : !grounded ? (move.falling ? PC_FALL : PC_JUMP) : land>=0 ? land : p.speed<.1f ? PC_IDLE :
	                            gunMove ? strafe : int(pedmove::gait(true,input.walk,input.sprint));
    if (offline && p.health>0 && !flying && !move.skydive) {
        const bool sprint=motion==PC_SPRINT || motion==PC_CRAWL;
        player::sprintEnergy.tick(sprint,motion==PC_RUN,rules.controls.neverTired,motion==PC_BREAST);
        if (motion==PC_RUN || motion==PC_SPRINT || (swimming && p.speed>.1f)) {
            const auto activity=swimming ? player::Fitness::Swim :
                sprint ? player::Fitness::Sprint : player::Fitness::Run;
            if (p.fitness.train(activity,1,p.maxHealth,p.health)) {
                p.fat=fmaxf(0,p.fat-15);
                p.muscle=fminf(1000,p.muscle+10);
            }
        }
    }
    const unsigned contacts=pc_actor_tick(motion,Step*pedmove::landingRate(motion==PC_LAND,input.sprint));
    if (contacts && grounded && !impact && !swimming && !flying && p.speed>.2f && audio::enabled()) {
        const aeped::Pos at{p.x,p.y,p.z+1};
        const float volume=input.walk ? -6.f : 0.f;
        if (contacts&1) aeped::footstep(true,volume,1,hit.surface,at);
        if (contacts&2) aeped::footstep(false,volume,1,hit.surface,at);
    }
}
}

bool pc_chute::airborne() { return move.skydive; }
extern "C" void pc_walk_launch(float x,float y,float z) {
    pc_car::clearSurf(0);
    move.climb=move.roll=move.deck=move.recovery=move.rollout=0;
    move.fightFall=false; move.hold=0;
    move.takeoff=move.open=move.skydive=swimming=jump=false;
    move.launchX=x; move.launchY=y; vertical=z;
    if (z) grounded=false;
    player::g.speed=hypotf(x,y);
    move.travelOffset=player::g.speed>0 ? atan2f(-x,y)-player::g.heading : 0;
}
extern "C" void pc_walk_rollout(float x,float y,float z,float initialSpeed,int elapsed,int shiftTicks) {
    // Preserve the clip cursor when control passes from car to walker.
    const auto& car=pc_car::current();
    combat={};
    move={};
    accumulator=0;
    drySteps=0;
    auto& p=player::g;
    p.x=x; p.y=y; p.z=z;
    p.heading=car.heading+(car.upZ()<0 ? 3.14159265f : 0);
    pc_walk_launch(pc_car::vx(car),pc_car::vy(car),car.vertical);
    grounded=vertical<=0;
    move.rollout=pc_actor_motion();
    move.rollFrame=elapsed;
    move.shiftTicks=shiftTicks;
    move.exitSpeed=initialSpeed*powf(.96f,elapsed*50*Step);
}
extern "C" void pc_walk_velocity(float* v) {
    float a=player::g.heading+move.travelOffset;
    v[0]=-sinf(a)*player::g.speed;
    v[1]=cosf(a)*player::g.speed;
    v[2]=vertical;
}
float pc_chute::verticalSpeed() { return vertical; }
void pc_chute::bail(float x,float y,float z,float heading,float speed,float vz) {
    pc_walk_resume(x,y,z);
    grounded=false;
    move.skydive=true;
    move.drift=fminf(30.f,fmaxf(-10.f,speed));
    vertical=fminf(vz,-2.f);
    player::g.heading=heading;
    if (!mp_playing() && !pc_weapons::inventory(1)->has(46)) pc_weapons::pickup(46,1);
}

bool pc_jetpack::active() {
    const bool equipped=mp_playing() ? mp_game::specialAction()==2 : pc_scm::rules().playerCombat.jetpack;
    return equipped && player::g.health>0 && !pc_car::current().occupied && !pc_scm::mountedCar();
}
float pc_jetpack::climbRate() { return active() ? vertical : 0.f; }
void pc_jetpack::controls(uint32_t held,bool drop) {
    move.thrust=int(bool(held&SA_INPUT_JUMP))-int(bool(held&(SA_INPUT_SECONDARY|SA_INPUT_DUCK)));
    if (drop) {
        if (mp_playing()) mp_game::handleProp(false,true);
        else {
            if (active()) dropPickup();
            pc_scm::runtime().endJetpack();
        }
        move.thrust=0;
    }
}

bool pc_weapons::rolling() { return move.roll && move.duck && !pc_car::current().occupied; }
float pc_weapons::travelOffset() { return move.travelOffset; }

bool pc_fight::fall(bool faceDown,int ms) {
    auto& p=player::g;
    if (!grounded || swimming || ::move.climb || ::move.skydive || ::move.rollout || ::move.recovery ||
        pc_jetpack::active() || pc_vehicle_busy() || pc_car::current().occupied || p.health<=0) return false;
    combat={};
    ::move.duck=false;
    ::move.roll=0;
    p.speed=0;
    ::move.recovery=faceDown ? PC_KNOCKDOWN : PC_FALL_BACK;
    ::move.hold=ms<0 ? -1 : int((int64_t(ms)*60+999)/1000);
    ::move.fightFall=true;
    pc_actor_tick(::move.recovery,0);
    if (pc_actor_motion()==::move.recovery) return true;
    cancelFall();
    return false;
}
bool pc_fight::recovering() { return ::move.fightFall; }
void pc_fight::cancelFall() {
    if (!::move.fightFall) return;
    ::move.fightFall=false;
    ::move.recovery=::move.hold=0;
    pc_actor_tick(PC_IDLE,0);
}
void pc_fight::interruptKnife() {
    if (combat.knifeTicks && combat.knifeTicks<134) pc_ped::playerHit();
}
void pc_ped::playerHit() {
    if (move.fightFall) return;
	const auto& p=player::g;
	aeped::sayPain(aeped::PAIN_CJ_BOXING,{p.x,p.y,p.z+1});
	combat={};
	combat.hurt=18;
}

namespace player {
bool isDown() { return move.rollout || move.recovery || g.health<=0; }
bool isSwimming() { return swimming; }
bool isDiving() { return move.diving || move.surfacing; }
int swimState() { return move.swim; }
bool isCrouching() { return move.duck; }
bool isClimbing() { return move.climb>0; }
bool inAir() { return !grounded && !swimming && !move.climb; }
bool jumping() { return inAir() && vertical>0; }
void scriptJump() { if (grounded && g.health>0) jump=true; }
void scriptCrouch(bool enabled) {
    if (!enabled) move.roll=0;
    move.duck=enabled && grounded && !pc_scm::rules().playerCombat.noDuck && !pc_car::current().occupied;
}
static bool probeClimb(float x,float y,float z,float heading,float& tx,float& ty,float& tz,float& crest) {
    const float fx=-sinf(heading),fy=cosf(heading);
    col::Hit wall{},top{},ceiling{};
    for (float height : {.45f,.85f,1.55f}) {
        const float a[]={x,y,z+height},b[]={x+fx*1.15f,y+fy*1.15f,z+height};
        if (!col::castSegment(a,b,wall) || fabsf(wall.nz)>.45f) continue;
        tx=wall.x+fx*.45f; ty=wall.y+fy*.45f;
        if (!col::groundAt(tx,ty,z+2.68f,z-1.f,top) || top.nz<.65f) continue;
        crest=tz=top.z;
        if (tz<z+.48f) {
            // A thin fence has no walkable top. Find the first clear crossing
            // and let gravity handle the drop on the far side.
            if (tz<z-.75f) continue;
            float rise=height+.15f;
            for (;rise<=2.66f;rise+=.15f) {
                const float from[]={x,y,z+rise},to[]={tx,ty,z+rise};
                if (!col::castSegment(from,to,ceiling)) break;
            }
            if (rise>2.66f) continue;
            crest=z+rise;
            bool blocked=false;
            for (float h:col::PED_SPHERE_Z) {
                float sx=tx,sy=ty;
                if (col::pushSphere(sx,sy,tz+h,col::PED_RADIUS)) blocked=true;
            }
            if (blocked) continue;
        }
        const float base[]={tx,ty,tz+.1f},head[]={tx,ty,crest+1.8f};
        const float start[]={x,y,z+1.6f},up[]={x,y,crest+1.8f};
        if (!col::castSegment(base,head,ceiling) && !col::castSegment(start,up,ceiling) &&
            !col::castSegment(up,head,ceiling)) return true;
    }
    return false;
}
bool climbTarget(float x,float y,float z,float heading,float& tx,float& ty,float& tz) {
    float crest;
    return probeClimb(x,y,z,heading,tx,ty,tz,crest);
}
// Probe each wrist independently. Diagonal approaches put the two
// hands at different depths, and a narrow post may only support one.
static Grip findGrip(int side) {
    const float c=cosf(g.heading),s=sinf(g.heading);
    const float x=move.tx+s*.45f,y=move.ty-c*.45f;
    for (float span : {.21f,.14f,.075f,0.f}) {
        const float dx=c*span*(side ? -1 : 1),dy=s*span*(side ? -1 : 1);
        const float a[]={x+dx+s*.38f,y+dy-c*.38f,move.crest-.16f};
        const float b[]={x+dx-s*.38f,y+dy+c*.38f,a[2]};
        col::Hit wall{},top{};
        if (!col::castSegment(a,b,wall) || fabsf(wall.nz)>.45f) continue;
        const float px=wall.x-s*.055f,py=wall.y+c*.055f;
        if (col::groundAt(px,py,move.crest+.12f,move.crest-.18f,top) && top.nz>.55f)
            return {px,py,top.z+.055f};
        // A vertical collision sheet may have no horizontal cap.
        float lo=a[2],hi=move.crest+.02f;
        for (int i=0;i<5;i++) {
            const float z=(lo+hi)*.5f;
            const float from[]={a[0],a[1],z},to[]={b[0],b[1],z};
            if (col::castSegment(from,to,top)) lo=z;
            else hi=z;
        }
        return {wall.x,wall.y,hi+.055f};
    }
    return {x,y,move.crest+.055f};
}

float climbGrip(int side,Grip& target) {
    if (!move.climb) return 0;
    target=move.hands[side];
    const int frame=move.total-move.climb;
    const int stand=frame-move.reach-move.pull;
    const bool vault=move.crest>move.tz;
    const float grab=move.reach ? ease(frame,20,32) : ease(frame,5,15);
    const int release=vault ? (side ? 39 : 22) : (side ? 23 : 15);
    return grab*(1-ease(stand,release,release+8));
}

bool scriptClimb() {
    if (move.climb || move.recovery || isDiving() || g.health<=0 || pc_vehicle_busy() || pc_car::current().occupied ||
        (!grounded && !swimming) || !probeClimb(g.x,g.y,g.z,g.heading,move.tx,move.ty,move.tz,move.crest)) return false;
    move.x=g.x; move.y=g.y; move.z=g.z;
    for (int side=0;side<2;side++) move.hands[side]=findGrip(side);
    const float height=move.crest-g.z;
    move.reach=height>2.02f ? 34 : 0;
    move.pull=height>1.45f ? 52 : 0;
    move.total=move.climb=move.reach+move.pull+(move.crest>move.tz ? 58 : 60);
    vertical=0; move.swim=0;
    jump=swimming=grounded=move.duck=move.duckEdge=move.diveEdge=false;
    combat={};
    return true;
}
}

void player::refillSprint() { sprintEnergy.refill(); }

extern "C" int pc_walk_spawn(pc_world_view* view) {
	auto& p=player::g;
	p.x=2495; p.y=-1664; p.z=13; p.heading=0; p.speed=0;
	if (!col::initStep()) return 0;
	col::Hit hit;
	if (!col::groundAt(p.x,p.y,p.z+2,p.z-5,hit)) return -1;
	p.z=hit.z;
	pc_weapons::reset(true);
	p.health=p.maxHealth=100; p.money=0;
    p.fitness={};
    player::refillSprint();
	p.armour=0; p.maxArmour=100;
	combat={};
	vertical=accumulator=0;
	jump=swimming=false; grounded=true;
    pc_car::clearSurf(0);
    move={}; p.maxBreath=p.breath=100;
	safe={p.x,p.y,p.z}; drySteps=0;
	view->yaw=0; view->pitch=.18f;
	camera(*view);
	fprintf(stderr,"Spawn: %.2f %.2f %.2f, %u nearby colliders\n",p.x,p.y,p.z,col::stats().nearCount);
	return 1;
}

int pc_car::surfCar() { return move.deck; }
void pc_scm::clearObjectSupport(int handle) {
    if (!handle || move.objectSupport==handle) move.objectSupport=0;
}
void pc_car::clearSurf(int handle) {
    if (!handle) {
        mp_game::standOnObject(0,0,0,0);
        pc_scm::clearObjectSupport();
    }
    if (!handle || move.deck==handle) move.deck=0;
}
void pc_car::followDeck() {
    if (!move.deck) return;
    auto& p=player::g;
    float x,y,z;
    if (p.health<=0 || current().occupied || pc_vehicle_busy() ||
        !deckPoint(move.deck,move.anchor,x,y,z) || hypotf(x-p.x,y-p.y)>6 || fabsf(z-p.z)>4) {
        move.deck=0;
        return;
    }
    p.x=x; p.y=y; p.z=z;
}

extern "C" void pc_walk_move(pc_world_view* view,const pc_actions* input,float turn,float look,float dt) {
	auto& p=player::g;
	dt=fminf(dt,.1f);
	if (turn || look) move.frameArrival=false;
    // Let a deliberate vertical stick movement escape the pedestrian
    // lock cone. Neutral input still acquires nearby targets offline.
    pc_actions manual;
    if (input->aim && !input->free_aim && fabsf(look)>.5f) {
        manual=*input;
        manual.free_aim=1;
        input=&manual;
    }
	pc_world_move(view,0,0,turn,-look,0,dt);
	const bool aiming=(input->aim && pc_weapons::armed()) || pc_weapons::aiming() || pc_scm::mountedCar();
	view->pitch=fminf(1.12f,fmaxf(aiming ? pc_weapons::FootPitchMin : -.35f,view->pitch));
    pc_car::followDeck();
    if (move.objectSupport) {
        scm::ObjectPose support;
        float x,y,z;
        if (!grounded || swimming || move.climb || p.health<=0 || pc_vehicle_busy() ||
            !pc_scm::supportPose(move.objectSupport,support)) move.objectSupport=0;
        else {
            mp_game::supportPoint(support,move.objectAnchor,x,y,z);
            if (hypotf(x-p.x,y-p.y)>6 || fabsf(z-p.z)>4) move.objectSupport=0;
            else { p.x=x; p.y=y; p.z=z; }
        }
    }
	if (outside(p.x,p.y,p.z)) recover();
    const auto& rules=pc_scm::rules();
    if (mp_playing() || !rules.skipPlayerCollisionLoad) col::update(p.x,p.y,p.z);
    // CPed::SetControllable combines 01B4 with FREEZE_CHAR_POSITION (04D7).
    if (mp_playing() ? mp_game::frozen() : rules.playerFrozen) {
        move.launchX=move.launchY=0;
        accumulator=vertical=p.speed=0;
        move.takeoff=jump=false;
        pc_actor_tick(PC_IDLE,dt);
        camera(*view);
        return;
    }
	jump|=input->jump!=0;
    if (pc_scm::mountedCar()) {
        move.deck=move.objectSupport=0;
        move.duck=false;
        move.roll=0;
        grounded=true;
        move.takeoff=swimming=jump=false;
        vertical=p.speed=0;
        pc_actions fixed=*input;
        fixed.world_x=fixed.world_y=0;
        fixed.sprint=fixed.jump=0;
        accumulator+=dt*60.f;
        while (accumulator>=1.f) {
            pc_weapons::tick(fixed,view->yaw,view->pitch);
            pc_actor_tick(PC_IDLE,Step);
            accumulator-=1.f;
        }
        camera(*view);
        return;
    }
    move.duckEdge|=input->duck!=0;
    move.diveEdge|=swimming && input->attack && !combat.held;
	if (input->attack && !combat.held) combat.queued=12;
	combat.held=input->attack;
	if (!col::nearPending()) {
		accumulator+=dt*60.f;
		while (accumulator>=1.f) {
			advance(*input,view->yaw,view->pitch);
			accumulator-=1.f;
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
	move.frameArrival=world::area()!=0;
	col::update(x,y,z);
	camera(*view);
}

extern "C" void pc_walk_jacked() {
    move.recovery=PC_JACKED;
    move.hold=12;
    pc_actor_tick(PC_JACKED,0);
    if (pc_actor_motion()!=PC_JACKED) move.recovery=PC_KNOCKDOWN;
}
extern "C" void pc_walk_resume(float x,float y,float z) {
	auto& p=player::g;
	p.x=x; p.y=y; p.z=z; p.speed=0;
	combat={};
	vertical=accumulator=0;
	jump=swimming=false;
    pc_car::clearSurf(0);
    move={};
	grounded=true;
	drySteps=0;
	pc_actor_tick(PC_IDLE,0);
}

extern "C" void pc_walk_camera(pc_world_view* view,float turn,float look,float dt) {
	if (turn || look) move.frameArrival=false;
	pc_world_move(view,0,0,turn,-look,0,dt);
	camera(*view);
}
