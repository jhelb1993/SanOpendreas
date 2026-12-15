#pragma once

namespace taxi {
void reset(unsigned completed = 0);
unsigned fares();
bool active();
bool update(bool allowed);
void tap();
const char* title();
const char* instruction();
}
