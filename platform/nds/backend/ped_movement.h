#pragma once

extern "C" {
// Finite, nonnegative movement blends and seven clip weights.
float pedApproach(float current, float target, float step);
unsigned pedWeights(float* weights, const float* targets, float step);
unsigned pedCycle(const float* walkRunSprint);
float pedTurn(float heading, float target, float maxTurn);
}
