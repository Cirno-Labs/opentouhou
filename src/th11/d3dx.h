#pragma once

#include "core/gfx.h"

// Projects animation geometry through the active camera. Preserves the
// matrix and vector operation order of the native D3DX9 calculations.

// Multiplies matrices with paired outer rows and sequential middle rows.
MAT4 D3dx_MatrixMultiply(const MAT4 *a, const MAT4 *b);

// Projects v through world and the camera to its viewport.
VEC3 D3dx_Vec3Project(VEC3 v, const GFX_VIEW *view, const MAT4 *world);

// Normalizes v, returning zero for tiny or unordered squared lengths.
VEC3 D3dx_Vec3Normalize(VEC3 v);

// Builds a left-handed camera with D3dx_Vec3Normalize's degeneracy rules.
MAT4 D3dx_MatrixLookAtLH(VEC3 eye, VEC3 at, VEC3 up);

// Transforms v with an implicit w of one, without perspective division.
VEC4 D3dx_Vec3Transform(VEC3 v, const MAT4 *matrix);
