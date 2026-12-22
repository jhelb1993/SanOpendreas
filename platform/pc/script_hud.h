#pragma once
#include "game/scm_hud.h"
#include "game/scm_sprites.h"

namespace pc_scm {
scm::SpriteCommands& scriptSprites();
bool markerPosition(const scm::ScriptRadar::Marker& marker,float& x,float& y,float* worldZ=nullptr);
const char* messageText(const char* key);
}
