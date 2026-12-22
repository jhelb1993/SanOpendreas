#pragma once

#ifdef __cplusplus
extern "C" {
#endif

// Point original asset readers at the installed game; nothing is copied or
// converted on disk.
void pc_anim_set_root(const char* path);

#ifdef __cplusplus
}
#endif

#ifdef __cplusplus
#include "engine/hash.h"
// Untagged ANPK vehicle tracks use frame names. Reserve the high positive
// range so they cannot be mistaken for regular ped bone IDs.
inline short pc_frame_tag(const char* name) {
    return short(0x4000 | (sa_hash::fnv1a(name)&0x3fff));
}
#endif
