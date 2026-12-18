#pragma once
#include "game/player.h"
#include "platform/pc/multiplayer.h"
extern "C" {
#include "platform/pc/gameplay.h"
}
namespace ctr {
int load();
void closeGame();
bool openCollision();
int linkCollision();
void closeCollision();
extern pc_world_view game;
void move(unsigned held, unsigned down, float dt);

} // namespace ctr
