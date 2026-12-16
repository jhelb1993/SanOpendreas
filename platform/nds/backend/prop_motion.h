#pragma once
#include <stdint.h>

// Position and normals Q12, velocity Q8 metres/s. Steps are 1..6 VBlanks.
extern "C" void propIntegrate(int32_t pos[3], int32_t velocity[3], unsigned steps);
extern "C" int propBounce(int32_t velocity[3], const int32_t normal[3], unsigned frictionQ12);
