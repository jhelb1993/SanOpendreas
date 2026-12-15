#pragma once

namespace save { struct Progress; }

namespace vigilante {
void reset(const save::Progress* progress = nullptr);
void saveProgress(save::Progress& progress);
bool update(bool allowed);
bool active();
bool target(int id);
void removed(int id);
const char* title();
const char* instruction();
void tap();
}
