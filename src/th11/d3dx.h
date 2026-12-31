#pragma once

#include "core/gfx.h"

// Reproduces the D3DX9 maths that animation geometry goes through, in
// the same order of float operations.

// Returns a * b. Rows 0 and 3 add their four products in pairs, rows 1
// and 2 from the first product on.
MAT4 D3dx_MatrixMultiply(const MAT4 *a, const MAT4 *b);

// Projects v through world and the camera to its viewport.
VEC3 D3dx_Vec3Project(VEC3 v, const GFX_VIEW *view, const MAT4 *world);

// Returns v scaled to length 1, or zero when its squared length is NaN
// or below 2^-46.
VEC3 D3dx_Vec3Normalize(VEC3 v);

// Returns a left-handed view matrix from eye towards at, normalizing its
// axes with D3dx_Vec3Normalize.
MAT4 D3dx_MatrixLookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Transforms v with an implicit w of one, without perspective division.
VEC4 D3dx_Vec3Transform(VEC3 v, const MAT4 *matrix);
