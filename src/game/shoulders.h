#pragma once
#include "engine/types.h"
#include <math.h>

namespace anim {
// CPed::ShoulderBoneRotation (MODEL_PLAYER only, after the anim update). On
// CJ the "breast" bones 301/302 are the deltoids: child of the upper arm,
// skinning the top of the shoulder. Anims key them with a fixed pose that only
// makes sense after this fix-up: the bone takes the upper arm's matrix, then
// its X (twist) Euler angle relative to the clavicle is halved. Without it the
// shoulder mesh sticks out as a box above the arm.
struct ShoulderBones { int breast, upperArm, clavicle; };
// CMatrix::ConvertToEulerAngles / ConvertFromEulerAngles for the one flag set
// the original uses here: Tait-Bryan, ORDER_ZYX (index order 2,1,0, which
// negates the angles) | SWAP_XZ. f is a row matrix (right, up, at).
static constexpr int E1 = 2, E2 = 1, E3 = 0;
// The two SWAP_XZ conversions cancel apart from halving the ZYX
// twist. Get sine and cosine directly from each atan2 pair. For the
// half-angle use the larger component to avoid cancellation near 0/pi.
inline void halveTwist(float (&f)[3][3]) {
	const float horizontal = sqrtf(f[E1][E1] * f[E1][E1] + f[E2][E1] * f[E2][E1]);
	const bool regular = horizontal > 1.0f / 524288.0f;
	const float a = regular ? f[E3][E2] : -f[E2][E3];
	const float b = regular ? f[E3][E3] : f[E2][E2];
	const float lenX = sqrtf(a * a + b * b);
	const float sx = lenX ? a / lenX : 0.0f, cx = lenX ? b / lenX : 1.0f;
	const float lenY = sqrtf(f[E3][E1] * f[E3][E1] + horizontal * horizontal);
	const float sy = lenY ? -f[E3][E1] / lenY : 0.0f, cy = lenY ? horizontal / lenY : 1.0f;
	float sz = 0.0f, cz = 1.0f;
	if (regular) {
		const float large = sqrtf(0.5f * (1.0f + fabsf(f[E1][E1]) / horizontal));
		const float small = (0.5f * f[E2][E1]) / (horizontal * large);
		if (f[E1][E1] >= 0.0f) {
			cz = large;
			sz = small;
		} else {
			cz = fabsf(small);
			sz = copysignf(large, f[E2][E1]);
		}
	}
	f[E1][E1] = cy * cz;
	f[E1][E2] = -(cx * sz) + cz * sx * sy;
	f[E1][E3] = sx * sz + cx * cz * sy;
	f[E2][E1] = cy * sz;
	f[E2][E2] = cx * cz + sx * sy * sz;
	f[E2][E3] = -(cz * sx) + cx * sy * sz;
	f[E3][E1] = -sy;
	f[E3][E2] = cy * sx;
	f[E3][E3] = cx * cy;
}

inline void shoulderBoneRotation(s32* world,const ShoulderBones (&shoulders)[2]) {
	for (const ShoulderBones& b : shoulders) {
		if (b.breast < 0 || b.upperArm < 0 || b.clavicle < 0) continue;
		const s32* U = world + b.upperArm * 12;
		const s32* C = world + b.clavicle * 12;
		s32* B = world + b.breast * 12;
		// rel = U * inverse(C) (row vectors); C's 3x3 is orthonormal here
		float rel[3][3], c[3][3];
		for (int r = 0; r < 3; r++)
			for (int k = 0; k < 3; k++) c[r][k] = (float)C[r * 3 + k] * (1.0f / 4096.0f);
		for (int r = 0; r < 3; r++)
			for (int k = 0; k < 3; k++)
				rel[r][k] = ((float)U[r * 3] * c[k][0] + (float)U[r * 3 + 1] * c[k][1] +
				             (float)U[r * 3 + 2] * c[k][2]) * (1.0f / 4096.0f);
		halveTwist(rel);
		// back into hierarchy space: B = rel * C, position = the upper arm's
		for (int r = 0; r < 3; r++)
			for (int k = 0; k < 3; k++)
				B[r * 3 + k] = (s32)((rel[r][0] * c[0][k] + rel[r][1] * c[1][k] + rel[r][2] * c[2][k]) * 4096.0f);
		B[9] = U[9];
		B[10] = U[10];
		B[11] = U[11];
	}
}

}
