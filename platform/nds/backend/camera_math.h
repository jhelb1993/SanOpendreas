#pragma once

struct CameraAngles { int sy, cy, sp, cp; }; // libnds Q12
struct CameraTrig { float sy, cy, sp, cp; };
struct CameraAxes { float right[3], up[3], forward[3]; };
extern "C" {
void cameraTrig(const CameraAngles*, CameraTrig*);
void cameraListener(const CameraAngles*, CameraAxes*);
void cameraSky(const CameraAngles*, CameraAxes*);
void cameraTranslation(int* xyz, float x, float y, float z);
}
