#pragma once
#include <stdint.h>

extern "C" {
// Plain decoding accepts a null destination for seek-only predictor updates.
void audioDecodeIma(int16_t*, const uint8_t*, unsigned, unsigned, int32_t*, const int16_t*, const int8_t*);
unsigned audioCandidates(const void* sounds, unsigned count, uint8_t* ids, int32_t* scores);
uint32_t audioSelect(uint8_t* ids, int32_t* scores, unsigned count, unsigned keep);
}

extern "C" {
unsigned audioDbGain(float db, const uint16_t* table);
unsigned audioPan(float pan);
unsigned audioChannelMasks(const int8_t* owners, unsigned count, unsigned usable, unsigned selected);
unsigned audioMixGains(const void* sounds, const uint8_t* ids, unsigned count, uint16_t* raw,
                       float master, unsigned paused, const uint16_t* table);
unsigned audioVoiceCounts(const void* sounds, unsigned count);
}
