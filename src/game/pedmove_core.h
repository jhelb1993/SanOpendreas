#pragma once

#include <stdint.h>

namespace pedmove {

enum MoveState : uint8_t { PEDMOVE_NONE, PEDMOVE_WALK, PEDMOVE_RUN, PEDMOVE_SPRINT };

struct State {
	float moveBlend;
	float prevBlend;
	MoveState moveState;
	uint8_t phase;
	bool stopR, restartStart, restartStop;
	float w[7];
};

struct Input {
	float walkLR, walkUD;     // pad stick, -128..128
	bool pedWalk;
	bool allowed;
	float camYaw;
};

void reset(State& s);
bool control(State& s, const Input& in, float timestep, float& aimHeading);
void turn(float& heading, float target, float dt, bool aiming);
// Digital directions face the requested heading on the first moving tick.
// Analogue turns use the same angular limit after that.
bool steer(State& s, const Input& in, float dt, float& heading);
constexpr MoveState gait(bool moving,bool walk,bool sprint) {
	return !moving ? PEDMOVE_NONE : walk ? PEDMOVE_WALK : sprint ? PEDMOVE_SPRINT : PEDMOVE_RUN;
}
constexpr float speed(MoveState state) {
	return state==PEDMOVE_SPRINT ? 7.4f : state==PEDMOVE_RUN ? 4.5f : state==PEDMOVE_WALK ? 1.3f : 0.f;
}
constexpr float stickScale(bool walk) { return walk ? .5f : 1.f; }
constexpr bool crouch(bool active,bool toggle,bool allowed,bool sprint,bool jump) {
	return allowed && !sprint && !jump && (active!=toggle);
}
constexpr float transitionTime(bool idle,bool fast) { return idle && fast ? .05f : .14f; }

// CTaskSimpleDuck::ControlDuckMove ramps the forward command per 50 Hz tick.
constexpr float duckCommand(float current,float target,float dt) {
    const float delta=.07f*50*dt;
    return target<current-delta ? current-delta : target>current+delta ? current+delta : target;
}
constexpr float duckStrideScale(float command) {
    const float magnitude=command<0 ? -command : command;
    return magnitude<=.001f ? 0.f : magnitude<.6f ? .6f : magnitude;
}
constexpr float DuckStepDelay=.2f;

// CPed::PlayFootSteps. The interval excludes its start and includes its end.
// Compare scaled ticks so integer IFP cursors and normalized phases agree.
template<class T> constexpr unsigned contacts(T before,T after,T duration,T delay=0) {
	if (duration<=0 || before<0 || after<0) return 0;
	auto crossed=[&](int numerator) {
		T mark=duration*numerator+delay*30;
		if (mark>duration*30) mark-=duration*30;
		return before<=after ? before*30<mark && after*30>=mark : before*30<mark || after*30>=mark;
	};
	return unsigned(crossed(2)) | (unsigned(crossed(17))<<1);
}

// CTaskSimpleJump::StartLaunchAnim and Launch. Convert 50 Hz game units to SI.
constexpr float JumpSpeed=8.5f/70.f*50.f;
constexpr float Gravity=.008f*50.f*50.f;
constexpr bool launchRight(float phase) {
	if (phase<0) return false;
	phase+=.367f;
	if (phase>1.f) phase-=1.f;
	return phase>=.5f;
}
constexpr bool runningLanding(float blend,bool held) { return held && blend>1.5f; }
constexpr int landingRate(bool running,bool sprint) { return running && sprint ? 2 : 1; }
void suspend(State& s);
void resume(State& s, bool moving);

enum Cycle { CYCLE_WALK, CYCLE_RUN, CYCLE_SPRINT };
float cycleWeight(const State& s, Cycle c);
Cycle dominantCycle(const State& s);
const char* phaseName(const State& s);
bool isRunning(const State& s);
bool isSprinting(const State& s);

}
