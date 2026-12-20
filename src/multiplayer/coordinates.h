#pragma once

namespace mp {
// open.mp NetworkBitStream::readPosVEC3 uses open intervals. RPC 17
// restricts player movement independently of entity and camera positions.
constexpr float WorldLimit=20000.f, WorldBottom=-1000.f, WorldTop=200000.f;
constexpr bool inWorld(float x,float y,float z) {
    return x>-WorldLimit && x<WorldLimit && y>-WorldLimit && y<WorldLimit &&
           z>WorldBottom && z<WorldTop;
}
}
