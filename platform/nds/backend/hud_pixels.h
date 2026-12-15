#pragma once
#include <stdint.h>

// ARM946E-S, main RAM only. Row operations receive clipped, positive sizes.
extern "C" {
void hudFill16(uint16_t* dst, unsigned width, unsigned height, unsigned color);
void hudBlend16(uint16_t* dst, unsigned width, unsigned height, unsigned color, unsigned alpha);
void hudMask16(uint16_t* dst, const uint8_t* coverage, unsigned width, unsigned height,
               unsigned pitch, unsigned color, unsigned alpha);
void hudBlit16(uint16_t* dst, const uint16_t* src, const uint8_t* alpha, unsigned width);
void hudScale16(uint16_t* dst, const uint16_t* src, const uint8_t* alpha, unsigned width,
                unsigned start, unsigned step);
void hudPackFont(uint8_t* dst, const uint8_t* src, unsigned groupsOfEight);
void hudSampleFont(uint8_t* dst, const uint8_t* atlas, const uint8_t* lut, unsigned width,
                   unsigned height, unsigned x, unsigned xStep, unsigned yStep);
void hudDilate(uint8_t* dst, const uint8_t* src, unsigned width, unsigned height, unsigned edge);
}
