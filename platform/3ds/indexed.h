#pragma once
#include "platform/vita/world_pack.h"
extern "C" {
#include "tools/portable/dff_mesh.h"
}

namespace ctr {
// Entries reference one immutable allocation in PICA-addressable memory.
// Skinned geometry uses the frame arena for positions so instances of the
// same model can have independent poses in the same command buffer.
struct Batch {
    unsigned material, first, count;
    float shade;
};
struct IndexedMesh {
    pc_vertex *fixed;
    uint16_t *indices;
    Batch *batches;
    unsigned count;
    void build(const dff_geometry &g, bool skinned);
    void release();
};
// Bind vertices and model transform once, then vary material state per batch.
bool beginIndexed(const pc_vertex *data);
void drawIndexed(const uint16_t *indices, unsigned count);
bool drawSkinned(const IndexedMesh &mesh, const dff_geometry &g, const float *positions, unsigned texture,
                 const unsigned *materials);
} // namespace ctr
