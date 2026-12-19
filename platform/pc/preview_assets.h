#pragma once
#include <stdint.h>
namespace pc_car { const uint8_t* previewPaint(int index); }
namespace preview {
#if defined(__vita__) || defined(__3DS__)
unsigned packedMesh(unsigned id,uint8_t* output,unsigned capacity);
bool packedTexture(unsigned key,uint8_t* output,uint16_t& width,uint16_t& height);
#endif
}
