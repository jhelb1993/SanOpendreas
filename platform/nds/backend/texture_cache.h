#pragma once
#include <stdint.h>
#include "assets/ds_formats.h"

// All functions operate on the resident ARM9 tables. The owners assert
// field offsets and entry sizes beside their private TexEntry definitions.
extern "C" {
uint32_t textureHash(const char* name);
int textureDirectoryIndex(const ds::TxdEntry* entries, int count, const char* name);
int worldTextureIndex(const void* pool, unsigned count, unsigned txd, uint32_t hash);
int worldNextUpload(const uint32_t* staged, unsigned words, unsigned start);
int worldTextureLru(const void* pool, unsigned count);
uint32_t worldTextureCounts(const void* pool, unsigned count);
int textureStateIndex(const uint8_t* state, unsigned count, unsigned stride, unsigned target);
int worldTexturePending(const void* pool, const uint16_t* ids, unsigned count, unsigned maxState);
int vehicleTextureIndex(const void* pool, unsigned count, uint32_t hash, uint32_t model, uint32_t generic);
const void* worldMaterial(const void* pool, const uint16_t* ids, unsigned count, uint32_t hash, unsigned state);
const void* vehicleMaterial(const void* pool, const uint16_t* ids, unsigned count, uint32_t hash, unsigned state);
const void* pedMaterial(const void* pool, const uint8_t* ids, unsigned count, uint32_t hash, unsigned state);
}
static_assert(sizeof(ds::TxdEntry) == 40 && sizeof(ds::TxdEntry::name) == 32);
