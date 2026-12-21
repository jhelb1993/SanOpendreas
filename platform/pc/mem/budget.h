#pragma once

#include <stddef.h>

namespace mem::budget {

constexpr int AUDIO_SOUNDS = 32;
#if defined(__3DS__) || defined(SANOPENDREAS_PSP)
constexpr size_t COL_CACHE_BYTES = 4 * 1024 * 1024;
#else
constexpr size_t COL_CACHE_BYTES = 64 * 1024 * 1024;
#endif
constexpr int COL_NEAR_MAX = 256;
constexpr int WORLD_SECTOR_SLOTS = 256;

constexpr size_t ANIM_CACHE_BYTES = 32 * 1024 * 1024;
constexpr int MAX_ANIM_BLOCKS = 64;
constexpr int MAX_ANIM_CLIPS = 4096;

}
