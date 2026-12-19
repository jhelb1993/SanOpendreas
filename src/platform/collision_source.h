#pragma once

namespace col { struct Model; struct ModelIndex; }

#ifndef ARM9
namespace world {
struct SectorView;
// A teleport can query its destination before the player has moved.
int sectorsAt(SectorView* out,int capacity,float x,float y);
}
#endif

namespace collision_source {

bool available();
bool index(col::ModelIndex* out, int count);
bool model(const col::ModelIndex& info, col::Model* out);

}
