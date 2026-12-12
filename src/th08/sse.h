#pragma once

#include "core/math/vec.h"

// Reproduces the SSE code path of the D3DX8 maths that the executable
// links statically and picks on a CPU with SSE. Its normalize differs from
// core/math/vec's exact one in the last bits, which replays see.

// Returns 1 / sqrt(x) as an Intel CPU's rsqrtss approximates it, to 12
// bits, bit for bit for every x, zero, infinity and NaN included.
float Sse_Rsqrt(float x);

// Returns v scaled to unit length as D3DXVec3Normalize does on SSE: one
// Newton step refines Sse_Rsqrt of the squared length. A vector whose
// squared length is below 2^-46 comes back as zero.
VEC3 Sse_Vec3Normalize(VEC3 v);
