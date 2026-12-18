#ifndef SANOPENDREAS_QEM_H
#define SANOPENDREAS_QEM_H

#include "cluster.h"

#include <stddef.h>
#include <stdint.h>

int qem_decimate(const cluster_vertex *vertices, size_t vertex_count,
                 const cluster_face *faces, size_t face_count, size_t target,
                 const uint8_t *bones, cluster_face **result, size_t *result_count);
// Pass vertex_count output positions in moved to allow rigid seam collapses.
int welded_decimate(cluster_vertex *moved, const cluster_vertex *vertices, size_t vertex_count,
                    const cluster_face *faces, size_t face_count, size_t target,
                    cluster_face **result, size_t *result_count);
int wedge_decimate(const cluster_vertex *vertices, size_t vertex_count,
                   const cluster_face *faces, size_t face_count, size_t target,
                   cluster_face **result, size_t *result_count);

#endif
