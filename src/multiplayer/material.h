#pragma once
#include <stdint.h>

// Wire colours are ABGR for textures, ARGB for text.
typedef struct {
    uint32_t color,background;
    uint16_t model;
    uint8_t kind,size,fontSize,bold,align;
    char txd[64],texture[64],text[257];
} mp_material;
