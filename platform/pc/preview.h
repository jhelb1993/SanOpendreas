#pragma once
#include "platform/pc/multiplayer.h"
#include "src/multiplayer/session.h"

namespace preview {
void update(original_world& world,const mp::Session& session);
void clear();
void draw(const mp::Session::Label& label,float x,float y,float w,float h,unsigned rgb);
}
