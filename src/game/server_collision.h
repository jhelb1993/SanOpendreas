#pragma once
#include <stdint.h>

namespace col {
// The renderer owns these packed records. They never enter the world LRU.
constexpr unsigned ServerSlots=24;
int bindServerModel(unsigned slot,void* record,uint16_t radius);
}
