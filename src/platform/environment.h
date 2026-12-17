#pragma once

// Clock and presentation inputs for CWeather and CTimeCycle.
namespace environment {
struct Clock { unsigned hour, minute, second; };
struct Overrides { int sky, index, weight; };
Clock clock();
Overrides colours();
bool weatherEffects();
void thunder();

inline float minutesToday() {
	const Clock t=clock();
	return float(t.hour*60+t.minute)+float(t.second)/60.f;
}
}
