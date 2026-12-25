#pragma once

#include "core/math/vec.h"

// Returns a + b brought into [-pi, pi], giving up after 18 turns as the
// original does.

float Angle_AddNormalize(float a, float b);

// Does what Angle_AddNormalize does, but gives up after 34 turns, as th10
// does.
float Angle_AddNormalizeWide(float a, float b);

// Rotates in by angle in the x-y plane and keeps z. out may point to in;
// the new y is then computed from the new x, as in the original.
void Angle_Rotate2D(VEC3 *out, const VEC3 *in, float angle);
