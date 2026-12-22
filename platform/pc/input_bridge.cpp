#include "platform/pc/input_bridge.h"

#include "game/pad.h"
#include "engine/input_bits.h"
#include "game/pedmove_core.h"
#include "game/trig.h"
#include "platform/pc/platform/input.h"

extern "C" void pc_actions_update(uint32_t held, uint32_t pressed, float camera_yaw,
                                   float dt, pc_actions *actions) {
	static pedmove::State motion;
	static float heading;
	static bool initialized;
	if (!initialized) {
		pedmove::reset(motion);
		initialized = true;
	}
	pc_input_submit(held, pressed);
	input::poll();
	pad::update(input::get());
	const pad::Pad& p = pad::get();
	if (dt > 0.1f) dt = 0.1f;
	const pedmove::Input movement = {(float)p.walkLR, (float)p.walkUD,
	                                 p.pedWalk, true, camera_yaw};
	const bool moving = pedmove::steer(motion,movement,dt,heading);
	float sine, cosine;
	trig::sincos(heading, sine, cosine);
	// Keyboard directions are digital. Keep the stick ramp for animation
	// state only, so movement starts on the first simulation tick.
	const float blend = pedmove::stickScale(p.pedWalk);
	actions->world_x = moving ? -sine * blend : 0.0f;
	actions->world_y = moving ? cosine * blend : 0.0f;
	actions->steering_x = !!(held & SA_INPUT_RIGHT) - !!(held & SA_INPUT_LEFT);
	actions->walk = p.pedWalk;
	actions->sprint = p.sprint;
	actions->jump = p.jumpJustDown;
	actions->duck = (pressed & SA_INPUT_DUCK)!=0;
	actions->attack = p.attack;
	actions->aim = p.target;
	actions->free_aim = 0;
	actions->interact = p.enterExitJustDown;
	pad::consumeEdges();
}
