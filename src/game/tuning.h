#pragma once
#include <stdint.h>

namespace scm {
// Parts use the same one-based byte encoding in the VM, renderer and saves.
const char* partName(int part);
int pairedPart(int part);
int partSlot(int part);
int paintCount(int model);
}
