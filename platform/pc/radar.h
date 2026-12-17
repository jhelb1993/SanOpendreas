#pragma once
#include "game/scm_hud.h"

namespace pc_radar {
const scm::ScriptRadar& traces();
const scm::HudVisibility& visibility();
void forgetChar(int handle);
// Queue one free-roam objective for the next SCM update. Sprite 0 uses a trace.
bool objective(float x,float y,float z,int sprite=0);
bool clearObjective();
}
