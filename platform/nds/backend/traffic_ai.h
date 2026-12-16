#pragma once

// ARM9 soft-float ABI. All inputs finite, limits and distances nonnegative.
extern "C" {
void trafficApplyPaths(void* nodes,unsigned count,const void* boxes,unsigned countAndKind);
float trafficSteer(float angle, float limit);
float trafficTarget(float gap, float stop, float turn, float cruise);
float trafficSignedAdvance(float speed, float delta, float step);
float trafficAdvance(float speed, float delta, float cruise);
bool trafficBrake(float gap, float stop, float speed, float threshold);
bool trafficSignalNear(const void* lights,unsigned count,const void* node);
bool routeLink(const void* from, const void* to, unsigned minSquared);
void routePosition(const void* node, float* xyz);
void routeInsert(void* candidates, int at, float distanceSquared, int index);
}
