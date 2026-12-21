#pragma once
#include "game/wanted_rules.h"

namespace pc_street {
// CCrime::ReportCrime / CWanted::ReportCrimeNow. Keys below Officer+Capacity
// identify pedestrians. Vehicle keys use the negative local car handle.
using wanted_rules::Crime;
void report(Crime type,int victim,bool reduced=false);
void gunshot(int shooter,int weapon,float x,float y,float z);
void aimAt(int actor);
void vehicleContacts();
}
