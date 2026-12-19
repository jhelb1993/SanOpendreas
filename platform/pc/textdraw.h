#pragma once
#include "src/multiplayer/session.h"

namespace pc_textdraw {
struct Bounds { float x,y,w,h; };
// Measurement and drawing use the same word breaks and selection rectangle.
Bounds layout(const mp::Session::Label& label,float width,float height,bool draw=false,
              bool selected=false,unsigned highlight=0);
}
