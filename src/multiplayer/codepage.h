#pragma once
namespace mp::text {
#include "codepage_data.inc"
// The wire carries single bytes. Keep lengths, colour spans and dialog
// indices in bytes and translate only at the input and rendering boundaries.
inline unsigned page=1252;
inline unsigned glyph(unsigned byte) { return indices[page-1250][byte-128]; }
inline unsigned decode(unsigned byte) { return byte<128 ? byte : unicode[glyph(byte)]; }
inline unsigned encode(unsigned cp) {
    if (cp<128) return cp;
    if (cp!=0xfffd) for (unsigned i=128;i<256;++i) if (decode(i)==cp) return i;
    return '?';
}
}
