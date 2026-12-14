// cc -std=c11 -O2 tools/tests/rigid_mesh_test.c tools/portable/qem.c -lm -o /tmp/rigid_mesh_test
#include "../portable/qem.h"

#include <assert.h>
#include <stdlib.h>

int main(void) {
    // Four coplanar panels with separate vertices at every UV seam.
    // A single quad should remain, with all four outer corners intact.
    cluster_vertex source[24], moved[24];
    cluster_face faces[8];
    const int dx[] = {0, 1, 1, 0, 1, 0}, dy[] = {0, 0, 1, 0, 1, 1};
    for (unsigned i = 0; i < 24; ++i) {
        source[i] = (cluster_vertex){(i / 6) % 2 + dx[i % 6], i / 12 + dy[i % 6], 0};
        if (i % 3 == 0) faces[i / 3] = (cluster_face){i, i + 1, i + 2, i / 6};
    }
    cluster_face *out = NULL;
    size_t count = 0;
    assert(welded_decimate(moved, source, 24, faces, 8, 2, &out, &count));
    assert(count == 2);
    unsigned corners = 0;
    for (size_t i = 0; i < count; ++i) {
        cluster_face f = out[i];
        unsigned ids[] = {f.a, f.b, f.c};
        for (unsigned j = 0; j < 3; ++j) {
            assert(ids[j] < 24 && ids[j] / 6 == f.material);
            cluster_vertex p = moved[ids[j]];
            assert((p.x == 0 || p.x == 2) && (p.y == 0 || p.y == 2) && p.z == 0);
            corners |= 1u << ((p.x == 2) + 2 * (p.y == 2));
        }
        cluster_vertex a = moved[f.a], b = moved[f.b], c = moved[f.c];
        assert((b.x-a.x)*(c.y-a.y) - (c.x-a.x)*(b.y-a.y) == 4);
    }
    assert(corners == 15);
    free(out);
    return 0;
}
