#pragma once
#include "platform/pc/multiplayer.h"
#include "src/multiplayer/session.h"

namespace scm { struct SpriteCommands; }
namespace preview {
void scriptTextures(original_world& world,scm::SpriteCommands& queue,unsigned* textures);
void update(original_world& world,const mp::Session& session);
void clear();
void draw(const mp::Session::Label& label,float x,float y,float w,float h,unsigned rgb);
}
