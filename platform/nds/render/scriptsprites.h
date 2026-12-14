#pragma once

#include "game/scm_sprites.h"

namespace scm { struct Fade; struct WorldRules; }

namespace scriptsprites {
extern scm::SpriteCommands commands;
void service();
void vblank();
void draw(const scm::Fade& fade, const scm::WorldRules& rules, bool crosshair);
}
