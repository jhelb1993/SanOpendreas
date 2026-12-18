#pragma once

namespace pc_ped { struct State; }
namespace mp_game { bool localClimber(const pc_ped::State& actor); }
namespace player {
struct Grip { float x,y,z; };
// World-space wrist target and contact weight for the current simulation tick.
float climbGrip(int side,Grip& target);
}
